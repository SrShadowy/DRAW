#include "coop_address.hpp"
#include "coop_protocol.hpp"
#include "net_text.hpp"

#include <QNetworkInterface>
#include <algorithm>
#include <optional>

namespace Draw::Coop {

namespace {

struct Ipv4Block {
    uint32_t base;
    uint32_t mask;
};

// Blocos conhecidos. Tailscale usa o CGNAT 100.64.0.0/10; Radmin VPN 26.0.0.0/8; Hamachi 25.0.0.0/8.
constexpr Ipv4Block kTailscaleBlock{0x64400000u, 0xFFC00000u};
constexpr Ipv4Block kRadminBlock{0x1A000000u, 0xFF000000u};
constexpr Ipv4Block kHamachiBlock{0x19000000u, 0xFF000000u};
constexpr Ipv4Block kPrivateBlocks[] = {
    {0x0A000000u, 0xFF000000u},   // 10.0.0.0/8
    {0xAC100000u, 0xFFF00000u},   // 172.16.0.0/12
    {0xC0A80000u, 0xFFFF0000u},   // 192.168.0.0/16
};

bool InBlock(uint32_t ip, Ipv4Block block) noexcept {
    return (ip & block.mask) == block.base;
}

bool IsVirtualAdapterName(const QString& iface_lower, const QString& combined_lower) {
    static constexpr const char* kVirtualTokens[] = {
        "docker", "veth", "br-", "virbr", "podman", "lxc", "lxd", "cni",
        "flannel", "vboxnet", "virtualbox", "vmnet", "vmware", "hyper-v",
        "vethernet", "wsl",
    };
    for (const char* token : kVirtualTokens) {
        if (iface_lower.contains(token) || combined_lower.contains(token)) {
            return true;
        }
    }
    return false;
}

std::optional<NetworkKind> ClassifyByName(const QString& iface_lower, const QString& combined_lower) {
    if (combined_lower.contains("tailscale")) {
        return NetworkKind::Tailscale;
    }
    if (combined_lower.contains("zerotier") || iface_lower.startsWith("zt")) {
        return NetworkKind::ZeroTier;
    }
    if (combined_lower.contains("radmin")) {
        return NetworkKind::RadminVpn;
    }
    if (combined_lower.contains("hamachi")) {
        return NetworkKind::Hamachi;
    }
    if (IsVirtualAdapterName(iface_lower, combined_lower)) {
        return NetworkKind::VirtualAdapter;
    }
    return std::nullopt;
}

int SortRank(NetworkKind kind) noexcept {
    switch (kind) {
        case NetworkKind::Tailscale: return 0;
        case NetworkKind::ZeroTier: return 1;
        case NetworkKind::RadminVpn: return 2;
        case NetworkKind::Hamachi: return 3;
        case NetworkKind::LocalNetwork: return 4;
        case NetworkKind::Other: return 5;
        case NetworkKind::VirtualAdapter: return 6;
    }
    return 6;
}

QString LabelFor(NetworkKind kind, const QString& human_name) {
    switch (kind) {
        case NetworkKind::Tailscale: return "Tailscale";
        case NetworkKind::ZeroTier: return "ZeroTier";
        case NetworkKind::RadminVpn: return "Radmin VPN";
        case NetworkKind::Hamachi: return "Hamachi";
        case NetworkKind::LocalNetwork: return NetText::tr("Rede local (") + human_name + ")";
        case NetworkKind::Other: return human_name;
        case NetworkKind::VirtualAdapter: return NetText::tr("Rede virtual (") + human_name + ")";
    }
    return human_name;
}

} // namespace

NetworkKind ClassifyNetwork(uint32_t ipv4, const QString& interface_name, const QString& human_name) {
    const QString iface_lower = interface_name.toLower();
    const QString combined_lower = (interface_name + " " + human_name).toLower();
    // O NOME vem primeiro: uma docker0/WSL pode very bem ter IP 100.64/10 (bloco Tailscale) e
    // nao deve ser oferecida como "Tailscale" para o amigo copiar.
    if (const auto by_name = ClassifyByName(iface_lower, combined_lower)) {
        return *by_name;
    }
    if (InBlock(ipv4, kTailscaleBlock)) {
        return NetworkKind::Tailscale;
    }
    if (InBlock(ipv4, kRadminBlock)) {
        return NetworkKind::RadminVpn;
    }
    if (InBlock(ipv4, kHamachiBlock)) {
        return NetworkKind::Hamachi;
    }
    for (const Ipv4Block& block : kPrivateBlocks) {
        if (InBlock(ipv4, block)) {
            return NetworkKind::LocalNetwork;
        }
    }
    return NetworkKind::Other;
}

NetworkKind ClassifyAddress(const QHostAddress& ip, const QString& interface_name,
                            const QString& human_name) {
    if (ip.protocol() == QAbstractSocket::IPv4Protocol) {
        return ClassifyNetwork(ip.toIPv4Address(), interface_name, human_name);
    }
    const QString iface_lower = interface_name.toLower();
    const QString combined_lower = (interface_name + " " + human_name).toLower();
    if (ip.toString().startsWith("fd7a:115c:a1e0:", Qt::CaseInsensitive)) {
        return NetworkKind::Tailscale;
    }
    if (const auto by_name = ClassifyByName(iface_lower, combined_lower)) {
        return *by_name;
    }
    if (ip.isUniqueLocalUnicast()) {
        return NetworkKind::LocalNetwork;
    }
    return NetworkKind::Other;
}

QString FormatHostPort(const QString& host, uint16_t port) {
    if (host.contains(':') && !host.startsWith('[')) {
        return QString("[%1]:%2").arg(host).arg(port);
    }
    return QString("%1:%2").arg(host).arg(port);
}

bool ParseHostPort(const QString& text, QString& host, uint16_t& port) {
    constexpr int kMaxPort = 65535;
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(' ')) {
        return false;
    }
    QString port_text;
    if (trimmed.startsWith('[')) {
        const int close = trimmed.indexOf(']');
        if (close < 0) {
            return false;
        }
        host = trimmed.mid(1, close - 1);
        const QString rest = trimmed.mid(close + 1);
        if (!rest.isEmpty() && !rest.startsWith(':')) {
            return false;
        }
        port_text = rest.mid(1);
    } else if (trimmed.count(':') == 1) {
        const int colon = trimmed.indexOf(':');
        host = trimmed.left(colon);
        port_text = trimmed.mid(colon + 1);
    } else if (trimmed.count(':') == 0) {
        host = trimmed;
    } else {
        host = trimmed;   // IPv6 sem colchetes: nao da para separar porta
    }
    if (host.isEmpty()) {
        return false;
    }
    if (port_text.isEmpty()) {
        port = kDefaultPort;
        return true;
    }
    bool ok = false;
    const int value = port_text.toInt(&ok);
    if (!ok || value < 1 || value > kMaxPort) {
        return false;
    }
    port = static_cast<uint16_t>(value);
    return true;
}

std::vector<LocalAddress> DetectLocalAddresses() {
    std::vector<LocalAddress> result;
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            const bool is_v4 = ip.protocol() == QAbstractSocket::IPv4Protocol;
            const bool is_v6 = ip.protocol() == QAbstractSocket::IPv6Protocol;
            if ((!is_v4 && !is_v6) || ip.isNull() || ip.isLoopback() || ip.isLinkLocal() ||
                ip.isMulticast()) {
                continue;
            }
            if (is_v6 && !ip.isGlobal() && !ip.isUniqueLocalUnicast()) {
                continue;
            }
            const NetworkKind kind = ClassifyAddress(ip, iface.name(), iface.humanReadableName());
            result.push_back({ip.toString(), kind, LabelFor(kind, iface.humanReadableName()), is_v6});
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const LocalAddress& a, const LocalAddress& b) {
        const int rank_a = SortRank(a.kind);
        const int rank_b = SortRank(b.kind);
        if (rank_a != rank_b) {
            return rank_a < rank_b;
        }
        return !a.is_ipv6 && b.is_ipv6;
    });
    return result;
}

} // namespace Draw::Coop
