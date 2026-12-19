#pragma once

#include <string>

namespace Draw {

class BenchRunner {
public:
    // `dump_canvas_path` (opcional): grava a camada ativa depois do traço em RGBA cru, para comparar
    // os pixels de duas variantes do motor fora do processo. Vazio = não grava.
    static int Run(const std::string& scenario, const std::string& dump_canvas_path = {});
};

} // namespace Draw
