#pragma once

#include <cstddef>
#include <filesystem>

// Peças internas do registro de queda (crash_log.cpp, crash_log_windows.cpp). O texto é montado numa
// área fixa, sem pedir memória, e vai para o arquivo em partes, da mais segura para a mais arriscada:
// se a memória estiver tão estragada que uma parte falhe, as anteriores já estão gravadas.
namespace Draw::CrashReport {

void SetFile(const std::filesystem::path& path);
[[nodiscard]] const std::filesystem::path& File() noexcept;

// Falso quando a causa já foi registrada (o terminate acaba em abort: vale a primeira).
[[nodiscard]] bool Begin() noexcept;
void Append(const char* format, ...) noexcept;
// Grava o que foi montado até aqui e esvazia a área.
void Flush() noexcept;

// O que cada sistema oferece.
void InstallSystemHandler() noexcept;
void RearmSystemHandler();
void AppendTimestamp() noexcept;
void AppendToFile(const char* text, std::size_t size) noexcept;
// Pilha, registradores, memória e módulos, para a queda registrada na thread que chama.
void WriteDetails() noexcept;

} // namespace Draw::CrashReport
