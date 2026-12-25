// CoopClient: a entrada na sala (protocolo 15). Os dois lados provam a senha e, dali em diante, a conexão
// vai cifrada. Só um anfitrião que conhece a senha consegue mandar um Welcome que abre.

#include "coop_auth.hpp"
#include "coop_client.hpp"
#include "net_text.hpp"

namespace Draw::Coop {

void CoopClient::OnConnected() {
    stage_ = Stage::AwaitChallenge;
    const Nonce nonce = RandomNonce();
    pake_ = std::make_unique<PakeExchange>(PakeRole::Guest, config_.password, nonce);
    conn_->Send(MsgType::Hello, Encode(HelloMsg{config_.app_version, nonce, pake_->Share()}));
}

void CoopClient::HandleChallenge(const Frame& frame) {
    const auto challenge = DecodeChallenge(frame.payload);
    if (stage_ != Stage::AwaitChallenge || !challenge || !pake_) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    const auto keys = pake_->Finish(challenge->share);
    pake_.reset();
    if (!keys) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    stage_ = Stage::AwaitWelcome;
    // A prova e o pedido saem juntos, no mesmo envio: se o Host recusasse a senha com o pedido ainda por
    // ler, o Windows cortaria a conexão e a recusa se perderia.
    conn_->Send(MsgType::Auth, Encode(AuthMsg{keys->guest_proof}));
    conn_->Secure(keys->guest_to_host, keys->host_to_guest, /*allow_plain_reject=*/true);
    if (resuming_) {
        // Volta com o token do Welcome e o ponto em que o fluxo do Host parou para mim.
        conn_->Send(MsgType::Resume, Encode(ResumeMsg{config_.nick, session_token_, rx_count_}));
    } else {
        conn_->Send(MsgType::Join, Encode(JoinMsg{config_.nick}));
    }
}

void CoopClient::HandleWelcome(const Frame& frame) {
    const auto welcome = DecodeWelcome(frame.payload);
    if (stage_ != Stage::AwaitWelcome || !welcome) {
        Fail(NetText::tr("A sala enviou uma mensagem inválida."));
        return;
    }
    // Welcome numa volta = o Host não me reconheceu (prazo vencido): sou um participante novo. O
    // que estava na fila era do participante antigo e não tem mais para onde ir.
    if (resuming_) {
        outbox_.Reset();
        action_marks_.clear();
        DiscardStrokeBatch();
        open_stroke_ref_ = 0;
    }
    ResetIncomingStream();
    my_id_ = welcome->peer_id;
    peers_ = welcome->peers;
    session_token_ = welcome->session_token;
    room_name_ = welcome->room_name;
    has_session_ = true;
    stage_ = Stage::AwaitSnapshot;
    emit networkNotice(NetworkNoticeKind::Loading, NetText::tr("Aguardando documento da sala..."), -1);
}

} // namespace Draw::Coop
