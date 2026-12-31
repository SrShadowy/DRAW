#pragma once

// Uma interface em arquivo (.interface, JSON). Ler nunca confia no arquivo: peça desconhecida ou
// repetida sai, tamanho fora da faixa é preso nela.

#include "interface_spec.hpp"
#include <optional>
#include <vector>

namespace Draw::Zones {

inline constexpr char kInterfaceSuffix[] = ".interface";
inline constexpr char kInterfacesFolderName[] = "interface";

[[nodiscard]] QByteArray ToJson(const InterfaceSpec& spec);
[[nodiscard]] std::optional<InterfaceSpec> FromJson(const QByteArray& bytes, QString* error = nullptr);

[[nodiscard]] bool SaveInterface(const QString& path, const InterfaceSpec& spec, QString* error = nullptr);
[[nodiscard]] std::optional<InterfaceSpec> LoadInterface(const QString& path, QString* error = nullptr);

// As do usuário: a pasta "interface" dentro da pasta de dados do DRAW. O Criador, que é outro
// programa, aponta para a mesma.
void SetInterfacesFolder(const QString& folder);
[[nodiscard]] QString InterfacesFolder();
// "Meu Essencial", "Meu Essencial 2"...: uma cópia nova nunca cai por cima de uma já salva.
[[nodiscard]] QString FreeCopyName(const QString& factory_name);
// O próprio nome, ou "nome 2", "nome 3"... se já houver uma salva com ele.
[[nodiscard]] QString FreeName(const QString& wanted);
[[nodiscard]] QString PathFor(const QString& name);
[[nodiscard]] std::vector<InterfaceSpec> LoadSaved();

} // namespace Draw::Zones
