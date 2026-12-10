#pragma once

#include <QHostAddress>
#include <QString>
#include <cstdint>
#include <vector>

namespace Draw::Coop {

enum class NetworkKind { Tailscale, ZeroTier, RadminVpn, Hamachi, LocalNetwork, Other, VirtualAdapter };

struct LocalAddress {
    QString ip;          // IPv4 ou IPv6 em texto (sem colchetes)
    NetworkKind kind = NetworkKind::Other;
    QString label;       // legivel: "Tailscale", "Rede local (Wi-Fi)", ...
    bool is_ipv6 = false;
};

// Classificacao pura (testavel): pelo bloco do IP e pelo nome da interface.
[[nodiscard]] NetworkKind ClassifyNetwork(uint32_t ipv4, const QString& interface_name,
                                          const QString& human_name);
[[nodiscard]] NetworkKind ClassifyAddress(const QHostAddress& ip, const QString& interface_name,
                                          const QString& human_name);

// "ip", "ip:porta", "nome.tailnet.ts.net:porta" ou "[ipv6]:porta". Sem porta -> kDefaultPort.
// false se vazio, porta fora de 1..65535 ou formato invalido.
[[nodiscard]] bool ParseHostPort(const QString& text, QString& host, uint16_t& port);
// Formata host:porta colocando colchetes em IPv6 literal.
[[nodiscard]] QString FormatHostPort(const QString& host, uint16_t port);

// Enderecos IPv4 e IPv6 (global/ULA) utilizaveis desta maquina: VPNs mesh primeiro, LAN depois,
// adaptadores virtuais locais (Docker/WSL/VM) por ultimo. Ignora loopback e link-local.
[[nodiscard]] std::vector<LocalAddress> DetectLocalAddresses();

} // namespace Draw::Coop
