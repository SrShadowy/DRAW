#include "coop_session.hpp"
#include "net_text.hpp"

#include <QCoreApplication>
#include <algorithm>
#include <array>

namespace Draw::Coop {

namespace {

constexpr int kPercentMax = 100;
constexpr uint64_t kBytesPerMebibyte = 1024ULL * 1024ULL;

// RGBA (0xRRGGBBAA). Tons saturados e distintos entre si, legiveis sobre papel claro ou escuro.
constexpr std::array<uint32_t, kMaxPeers> kPeerPalette = {
    0xE53935FFu,   // vermelho (Host)
    0x1E88E5FFu,   // azul
    0x43A047FFu,   // verde
    0xFB8C00FFu,   // laranja
    0x8E24AAFFu,   // roxo
    0x00ACC1FFu,   // ciano
    0xD81B60FFu,   // rosa
    0x6D4C41FFu,   // marrom
};

} // namespace

uint32_t PeerColorFor(uint16_t peer_id) noexcept {
    return kPeerPalette[peer_id % kPeerPalette.size()];
}

QString DescribeReject(RejectReason reason) {
    switch (reason) {
        case RejectReason::VersionMismatch:
            return NetText::tr("Versão do DRAW incompatível com a da sala.");
        case RejectReason::WrongPassword:
            return NetText::tr("Senha incorreta.");
        case RejectReason::RoomFull:
            return NetText::tr("A sala está cheia.");
        case RejectReason::BadNickname:
            return NetText::tr("Apelido inválido ou já em uso na sala.");
        case RejectReason::ProtocolError:
            return NetText::tr("Erro de comunicação com a sala.");
        case RejectReason::Timeout:
            return NetText::tr("Tempo de resposta esgotado.");
        case RejectReason::HostClosed:
            return NetText::tr("A sala foi encerrada pelo anfitrião.");
        case RejectReason::Removed:
            return NetText::tr("O anfitrião tirou você da sala.");
        case RejectReason::Banned:
            return NetText::tr("Você não pode entrar nesta sala: o anfitrião bloqueou a entrada.");
    }
    return NetText::tr("A sala recusou a conexão.");
}

QString DescribeRejected(RejectedReason reason) {
    switch (reason) {
        case RejectedReason::NotAllowed:
            return NetText::tr("Você não tem permissão para editar esta camada.");
        case RejectedReason::NoSuchLayer:
            return NetText::tr("A camada não existe mais na sala.");
        case RejectedReason::Invalid:
            return NetText::tr("A sala recusou a edição.");
        case RejectedReason::Conflict:
            return NetText::tr("Outro participante alterou essa área antes; sincronizando.");
    }
    return NetText::tr("A sala recusou a edição.");
}

QString DescribeRoomMode(RoomMode mode) {
    switch (mode) {
        case RoomMode::PerLayer:
            return QCoreApplication::translate("Coop", "Cada um nas suas camadas");
        case RoomMode::Free:
            return QCoreApplication::translate("Coop", "Livre");
        case RoomMode::HostOnly:
            return QCoreApplication::translate("Coop", "Só o anfitrião pinta");
    }
    return QString();
}

QString FormatSnapshotProgress(const QString& verb, uint64_t done_bytes,
                               uint64_t total_bytes, int* out_percent) {
    int percent = kPercentMax;
    if (total_bytes > 0) {
        const uint64_t clamped = std::min(done_bytes, total_bytes);
        percent = std::clamp(
            static_cast<int>((static_cast<double>(clamped) * kPercentMax) /
                             static_cast<double>(total_bytes)),
            0, kPercentMax);
    }
    if (out_percent) {
        *out_percent = percent;
    }
    if (total_bytes >= kBytesPerMebibyte) {
        const double done_mb = static_cast<double>(std::min(done_bytes, total_bytes)) /
                               static_cast<double>(kBytesPerMebibyte);
        const double total_mb = static_cast<double>(total_bytes) /
                                static_cast<double>(kBytesPerMebibyte);
        return QString("%1... %2% (%3 / %4 MB)")
            .arg(verb)
            .arg(percent)
            .arg(done_mb, 0, 'f', 1)
            .arg(total_mb, 0, 'f', 1);
    }
    return QString("%1... %2%").arg(verb).arg(percent);
}

} // namespace Draw::Coop
