#pragma once

// Qual interface o DRAW monta ao abrir. Fica num arquivo pequeno ao lado das interfaces do usuário
// (em_uso.json), que o Criador também lê, e guarda só a referência: editar a interface depois vale na próxima abertura.

#include "interface_spec.hpp"
#include <optional>

namespace Draw::Zones {

// O pedido que InstallInterface entende: a chave de fábrica ou o caminho do arquivo. Vazio = os
// painéis encaixados de sempre.
[[nodiscard]] QString RequestFor(const InterfaceSpec& spec);
[[nodiscard]] QString ChosenInterface();

// A interface de um pedido; nada quando ele é vazio ou o arquivo sumiu.
[[nodiscard]] std::optional<InterfaceSpec> FindInterface(const QString& request, QString* error = nullptr);

// As cores da interface valem no DRAW? Desligado de fábrica: fica o tema das Preferências.
[[nodiscard]] bool UsesInterfaceColors();
[[nodiscard]] bool RememberInterfaceColors(bool on, QString* error = nullptr);

// Vazio volta aos painéis encaixados.
[[nodiscard]] bool RememberInterface(const QString& request, QString* error = nullptr);

// Sem o menu à vista não há como chegar às Preferências e desfazer a escolha.
[[nodiscard]] bool HasMenu(const InterfaceSpec& spec);

// O nome e a frase que o usuário lê, no idioma dele; a interface criada por ele fica com o nome que deu.
[[nodiscard]] QString ShownName(const InterfaceSpec& spec);
[[nodiscard]] QString DetailsOf(const InterfaceSpec& spec);

} // namespace Draw::Zones
