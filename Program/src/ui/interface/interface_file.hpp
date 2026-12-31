#pragma once

// Uma interface em arquivo (.interface, JSON). Ler nunca confia no arquivo: peça desconhecida ou
// repetida sai, tamanho fora da faixa é preso nela.

#include "interface_spec.hpp"
#include <optional>
#include <vector>

namespace Draw::Zones {

inline constexpr char kInterfaceSuffix[] = ".interface";

[[nodiscard]] QByteArray ToJson(const InterfaceSpec& spec);
[[nodiscard]] std::optional<InterfaceSpec> FromJson(const QByteArray& bytes, QString* error = nullptr);

[[nodiscard]] bool SaveInterface(const QString& path, const InterfaceSpec& spec, QString* error = nullptr);
[[nodiscard]] std::optional<InterfaceSpec> LoadInterface(const QString& path, QString* error = nullptr);

// As do usuário, na pasta de dados do programa.
[[nodiscard]] QString InterfacesFolder();
[[nodiscard]] QString PathFor(const QString& name);
[[nodiscard]] std::vector<InterfaceSpec> LoadSaved();
// A que está "em uso": é ela que abre na próxima vez.
[[nodiscard]] QString CurrentPath();

} // namespace Draw::Zones
