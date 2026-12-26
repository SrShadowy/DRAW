#pragma once

#include <cstdint>

namespace Draw::CrashReport {

struct FunctionName {
    const char* text = nullptr;   // vale até a próxima consulta
    uint32_t offset = 0;          // distância do começo da função
};

// A função que contém `rva` (deslocamento dentro do módulo), lida da tabela de símbolos que o MinGW
// deixa no próprio .exe/.dll. Sem tabela (DLL do sistema, driver, kit MSVC), `text` vem nulo.
[[nodiscard]] FunctionName FindFunction(const wchar_t* module_path, uint32_t rva) noexcept;

} // namespace Draw::CrashReport
