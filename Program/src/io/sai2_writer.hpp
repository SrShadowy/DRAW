#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include <string>
#include <vector>

namespace Draw {

/// Relatório de compatibilidade para exportação em formato Paint Tool SAI 2 (.sai2)
struct Sai2CompatibilityReport {
    bool is_fully_representable = true;
    std::vector<std::string> warnings;
};

// Gravador de contêiner binário compatível com Paint Tool SAI 2 (.sai2)
class Sai2Writer {
public:
    /// Salva o documento no formato .sai2 com escrita atômica e backup
    static Status SaveToFile(const std::string& filepath, const Canvas& canvas);

    /// Analisa se o documento possui propriedades que não podem ser preservadas fielmente no .sai2
    static Sai2CompatibilityReport CheckCompatibility(const Canvas& canvas);
};

} // namespace Draw
