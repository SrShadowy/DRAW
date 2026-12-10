#pragma once

#include "../core/types.hpp"
#include "../core/canvas.hpp"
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

    // Detecta formato e carrega no Canvas. `report` (opcional) so e preenchido para .draw.
    Status OpenDocument(const std::string& filepath, Canvas& out_canvas,
                        DrawLoadReport* report = nullptr);

    // Salva documento em formato nativo (.draw) ou .sai2 conforme a extensão
    Status SaveDocument(const std::string& filepath, const Canvas& canvas);

    // Exporta imagem rasterizada (PNG, JPEG, BMP)
    Status ExportImage(const std::string& filepath, const Canvas& canvas, bool flatten_paper = true, int quality = -1);

private:
    Sai2Reader sai2_reader_;
    Sai1Reader sai1_reader_;
};

} // namespace Draw
