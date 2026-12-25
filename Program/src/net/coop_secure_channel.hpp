#pragma once

#include "coop_auth.hpp"
#include <memory>
#include <optional>

namespace Draw::Coop {

// O canal cifrado de uma conexão, depois que os dois provaram a senha. Cada quadro vira um
// MsgType::Sealed: tipo e conteúdo cifrados e autenticados (XChaCha20-Poly1305), com uma chave por
// sentido que muda a cada quadro. Quadro alterado, repetido, trocado de ordem ou faltando não abre.
class SecureChannel {
public:
    SecureChannel(const SecretBytes& send_key, const SecretBytes& receive_key);
    ~SecureChannel();
    SecureChannel(const SecureChannel&) = delete;
    SecureChannel& operator=(const SecureChannel&) = delete;

    // `frame` = quadro inteiro, com cabeçalho. Chamar na ordem exata em que os bytes vão para o socket.
    [[nodiscard]] Bytes Seal(const Bytes& frame);
    // Vazio = não é um quadro deste canal, na ordem certa: derrubar a conexão.
    [[nodiscard]] std::optional<Frame> Open(const Frame& sealed);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace Draw::Coop
