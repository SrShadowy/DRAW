#pragma once

#include "coop_protocol.hpp"
#include <string>

namespace Draw::Coop {

// Prova de senha do handshake (ficha 16 §4):
// 1. Deriva chave com PBKDF2-HMAC-SHA256(constante_dominio || senha, constante_dominio || host_nonce).
// 2. Gera HMAC-SHA256(chave_derivada, constante_dominio || host_nonce || client_nonce).
// A senha nunca trafega; os nonces impedem replay e o PBKDF2 encarece forca bruta offline.
[[nodiscard]] AuthProof ComputeAuthProof(const std::string& password,
                                         const Nonce& host_nonce,
                                         const Nonce& client_nonce);

// Nonce de fonte criptografica do sistema (QRandomGenerator::system()).
[[nodiscard]] Nonce RandomNonce();

// Comparacao em tempo constante (nao vaza por tempo quantos bytes bateram).
[[nodiscard]] bool ProofEquals(const AuthProof& a, const AuthProof& b) noexcept;

} // namespace Draw::Coop
