#pragma once

// Qual interface o DRAW monta ao abrir. Fica num arquivo pequeno ao lado das interfaces do usuário
// (em_uso.json) e guarda só a referência: editar a interface depois vale na próxima abertura.

#include "interface_spec.hpp"

namespace Draw::Zones {

// O pedido que InstallInterface entende: a chave de fábrica ou o caminho do arquivo. Vazio = os
// painéis encaixados de sempre.
[[nodiscard]] QString RequestFor(const InterfaceSpec& spec);
[[nodiscard]] QString ChosenInterface();

// Vazio volta aos painéis encaixados.
[[nodiscard]] bool RememberInterface(const QString& request, QString* error = nullptr);

// Sem o menu à vista não há como chegar às Preferências e desfazer a escolha.
[[nodiscard]] bool HasMenu(const InterfaceSpec& spec);

// O nome e a frase que o usuário lê, no idioma dele; a interface criada por ele fica com o nome que deu.
[[nodiscard]] QString ShownName(const InterfaceSpec& spec);
[[nodiscard]] QString DetailsOf(const InterfaceSpec& spec);

} // namespace Draw::Zones
