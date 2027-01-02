#include "file_manager.hpp"
#include "kra_reader.hpp"
#include "psd_reader.hpp"
#include "psd_writer.hpp"
#include "raster_image_codec.hpp"
#include "../core/base/logger.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <new>
#include <string_view>

namespace Draw {

namespace {

constexpr double kImportedImageDpi = 300.0;
constexpr double kBytesPerMiB = 1024.0 * 1024.0;
constexpr int kRgbaChannels = 4;

bool EndsWithCaseInsensitive(std::string_view text, std::string_view suffix) noexcept {
    if (text.size() < suffix.size()) {
        return false;
    }
    const size_t offset = text.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(text[offset + i]);
        const unsigned char b = static_cast<unsigned char>(suffix[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

} // namespace

Status FileManager::OpenDocument(const std::string& filepath, Canvas& out_canvas,
                                 DrawLoadReport* report) {
    // Cada leitor confere os tamanhos antes de alocar; isto é a rede de segurança para o arquivo que,
    // mesmo coerente, não cabe na memória desta máquina.
    try {
        return ReadDocument(filepath, out_canvas, report);
    } catch (const std::bad_alloc&) {
        out_canvas.ClearLayers();   // devolve logo o que já tinha entrado
        LOG_ERROR("IO", "Sem memória para abrir o arquivo: {}", filepath);
        return Status::OutOfMemory;
    }
}

Status FileManager::ReadDocument(const std::string& filepath, Canvas& out_canvas,
                                 DrawLoadReport* report) {
    auto t_start = std::chrono::steady_clock::now();
    LOG_INFO("IO", "Iniciando abertura de documento: {}", filepath);

    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        LOG_ERROR("IO", "Falha ao abrir arquivo (não encontrado ou sem permissão): {}", filepath);
        return Status::IOError;
    }

    char magic[16] = {0};
    file.read(magic, sizeof(magic));
    const std::streamsize bytes_read = file.gcount();
    file.close();

    Status status = Status::UnsupportedVersion;

    if (bytes_read >= 4) {
        if (std::memcmp(magic, "DRAW_CANVAS", 11) == 0) {
            LOG_DEBUG("IO", "Formato identificado: DRAW nativo");
            DrawLoadReport draw_report;
            status = DrawIO::Load(filepath, out_canvas, &draw_report);
            if (IsOk(status) && draw_report.dropped_tiles > 0) {
                LOG_WARN("IO", "Arquivo danificado: {} tile(s) ilegivel(is) ficaram em branco: {}",
                         draw_report.dropped_tiles, filepath);
            }
            if (report) {
                *report = draw_report;
            }
        } else if (static_cast<uint8_t>(magic[0]) == 0x49 && static_cast<uint8_t>(magic[1]) == 0x49) {
            LOG_DEBUG("IO", "Formato identificado: Paint Tool SAI 1 (.sai)");
            status = sai1_reader_.LoadFromFile(filepath, out_canvas);
        } else if (std::memcmp(magic, "SAI-", 4) == 0) {
            LOG_DEBUG("IO", "Formato identificado: Paint Tool SAI 2 (.sai2)");
            status = sai2_reader_.LoadFromFile(filepath, out_canvas);
        } else if (std::memcmp(magic, "8BPS", 4) == 0) {
            LOG_DEBUG("IO", "Formato identificado: Adobe Photoshop (.psd/.psb)");
            status = PsdReader::LoadFromFile(filepath, out_canvas, report);
        } else if (static_cast<uint8_t>(magic[0]) == 0x50 && static_cast<uint8_t>(magic[1]) == 0x4B
                   && static_cast<uint8_t>(magic[2]) == 0x03 && static_cast<uint8_t>(magic[3]) == 0x04
                   && EndsWithCaseInsensitive(filepath, ".kra")) {
            LOG_DEBUG("IO", "Formato identificado: Krita (.kra)");
            status = KraReader::LoadFromFile(filepath, out_canvas, report);
        }
    }

    if (!IsOk(status)) {
        RasterImageBuffer img;
        if (DecodeRasterImageFile(filepath, img)) {
            LOG_DEBUG("IO", "Formato identificado: Imagem Raster ({}x{})", img.width, img.height);
            out_canvas = Canvas(img.width, img.height, kImportedImageDpi);
            Layer* layer = out_canvas.ActiveLayer();
            if (layer) {
                layer->SetName(TranslateUiText("Draw::UiText", "Imagem Importada"));
                for (int32_t y = 0; y < img.height; ++y) {
                    const uint8_t* row = img.rgba8888.data()
                        + static_cast<size_t>(y) * static_cast<size_t>(img.width) * kRgbaChannels;
                    for (int32_t x = 0; x < img.width; ++x) {
                        const size_t px = static_cast<size_t>(x) * kRgbaChannels;
                        if (row[px + 3] > 0) {
                            layer->Grid().SetPixel(x, y, Color32(row[px + 0], row[px + 1], row[px + 2], row[px + 3]));
                        }
                    }
                }
                layer->Grid().PruneEmptyTiles();
            }
            status = Status::Success;
        }
    }

    auto t_end = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

    if (IsOk(status)) {
        LOG_INFO("IO", "Documento carregado com sucesso: {}x{} px, {} camada(s) em {:.1f}ms",
                 out_canvas.Width(), out_canvas.Height(), out_canvas.LayerCount(), ms);
    } else {
        LOG_WARN("IO", "Falha ao reconhecer ou decodificar arquivo '{}' (código: {})",
                 filepath, static_cast<int>(status));
    }

    return status;
}

Status FileManager::SaveDocument(const std::string& filepath, const Canvas& canvas) {
    auto t_start = std::chrono::steady_clock::now();
    const size_t ram_bytes = canvas.TotalMemoryBytes();
    const double ram_mb = static_cast<double>(ram_bytes) / kBytesPerMiB;
    LOG_INFO("IO", "Salvando documento ({}) - Dimensões: {}x{}, Camadas: {}, RAM pixels: {:.2f} MB ({} bytes)",
             filepath, canvas.Width(), canvas.Height(), canvas.LayerCount(), ram_mb, ram_bytes);

    Status status = Status::Success;
    if (EndsWithCaseInsensitive(filepath, ".sai2")) {
        status = Sai2Writer::SaveToFile(filepath, canvas);
    } else if (EndsWithCaseInsensitive(filepath, ".psd")) {
        status = PsdWriter::SaveToFile(filepath, canvas);
    } else if (EndsWithCaseInsensitive(filepath, ".psb")) {
        status = PsdWriter::SaveToFile(filepath, canvas, {.variant = PsdVariant::Psb});
    } else if (EndsWithCaseInsensitive(filepath, ".sai")
               || EndsWithCaseInsensitive(filepath, ".kra")
               || EndsWithCaseInsensitive(filepath, ".webp")) {
        status = Status::NotImplemented;
    } else if (EndsWithCaseInsensitive(filepath, ".png")
               || EndsWithCaseInsensitive(filepath, ".jpg")
               || EndsWithCaseInsensitive(filepath, ".jpeg")
               || EndsWithCaseInsensitive(filepath, ".bmp")
               || EndsWithCaseInsensitive(filepath, ".ppm")) {
        status = ImageExporter::Export(filepath, canvas, true);
    } else {
        status = DrawIO::Save(filepath, canvas);
    }

    auto t_end = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

    if (IsOk(status)) {
        LOG_INFO("IO", "Documento salvo com sucesso em {:.1f}ms: {}", ms, filepath);
    } else {
        LOG_ERROR("IO", "Falha ao salvar documento em '{}' (código: {})", filepath, static_cast<int>(status));
    }

    return status;
}

bool FileManager::CanSaveDocumentTo(const std::string& filepath) noexcept {
    return EndsWithCaseInsensitive(filepath, ".draw")
        || EndsWithCaseInsensitive(filepath, ".sai2")
        || EndsWithCaseInsensitive(filepath, ".psd")
        || EndsWithCaseInsensitive(filepath, ".psb")
        || EndsWithCaseInsensitive(filepath, ".png")
        || EndsWithCaseInsensitive(filepath, ".jpg")
        || EndsWithCaseInsensitive(filepath, ".jpeg")
        || EndsWithCaseInsensitive(filepath, ".bmp")
        || EndsWithCaseInsensitive(filepath, ".ppm");
}

Status FileManager::ExportImage(const std::string& filepath, const Canvas& canvas, bool flatten_paper, int quality) {
    LOG_INFO("IO", "Exportando imagem raster: {} (qualidade: {})", filepath, quality);
    const Status status = ImageExporter::Export(filepath, canvas, flatten_paper, quality);
    if (!IsOk(status)) {
        LOG_ERROR("IO", "Erro ao exportar imagem para {}", filepath);
    }
    return status;
}

} // namespace Draw
