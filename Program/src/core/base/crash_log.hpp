#pragma once

#include <string>

namespace Draw {

// Daqui em diante, uma queda do programa deixa no log o motivo: exceção que ninguém tratou, abort e,
// no Windows, falha de acesso e afins, com a função que falhou, a pilha de chamadas, os registradores,
// a memória livre e os módulos carregados.
// Grava direto no arquivo, sem passar pelo Logger: na queda a memória pode ter acabado e a trava da
// fila pode estar presa. A queda em si não muda: o sistema segue tratando como antes.
// Fica de fora o que encerra o processo sem avisar: driver ou outro programa que chama
// TerminateProcess/ExitProcess, e o encerramento imediato do Windows (fail fast). Dessas quedas fica
// só o aviso da abertura seguinte (ui/common/session_marker).
void InstallCrashLog(const std::string& log_file_path);

// O Windows guarda um só aviso de queda por processo, e um módulo carregado depois (driver, overlay)
// pode pôr o dele no lugar. Põe o do DRAW de volta e, na primeira troca, diz no log quem o tirou.
// Barato: pode ser chamado a cada traço. Não faz nada nos outros sistemas.
void RearmCrashLog();

} // namespace Draw
