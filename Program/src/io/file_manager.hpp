#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include "draw_io.hpp"
#include "sai2_reader.hpp"
#include "sai2_writer.hpp"
#include "sai1_reader.hpp"
#include "image_exporter.hpp"
#include <string>

namespace Draw {

// Orquestrador Unificado de Arquivos (Auto-detecta .draw, .sai, .sai2 e imagens)
class FileManager {
public:
    FileManager() = default;
    ~FileManager() = default;

    // Detecta formato e carrega no Canvas. `report` (opcional): ladrilhos danificados do .draw e
    // o que o .kra tinha e o DRAW não abre.
    Status OpenDocument(const std::string& filepath, Canvas& out_canvas,
                        DrawLoadReport* report = nullptr);

    // Salva documento em formato nativo (.draw), .sai2 ou .psd conforme a extensão. Formato que o
    // DRAW só lê (.sai, .kra, .webp) devolve NotImplemented: gravar .draw com esse nome estragaria
    // o arquivo para os outros programas.
    Status SaveDocument(const std::string& filepath, const Canvas& canvas);

    // O "Salvar" (sem diálogo) pode gravar neste caminho no formato da extensão? (.draw, .sai2,
    // .psd e as imagens que SaveDocument exporta achatadas)
    [[nodiscard]] static bool CanSaveDocumentTo(const std::string& filepath) noexcept;

    // Exporta imagem rasterizada (PNG, JPEG, BMP)
    Status ExportImage(const std::string& filepath, const Canvas& canvas, bool flatten_paper = true, int quality = -1);

private:
    Status ReadDocument(const std::string& filepath, Canvas& out_canvas, DrawLoadReport* report);

    Sai2Reader sai2_reader_;
    Sai1Reader sai1_reader_;
};

} // namespace Draw
