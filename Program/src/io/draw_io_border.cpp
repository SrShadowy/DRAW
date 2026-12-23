#include "draw_io_border.hpp"
#include "draw_format.hpp"
#include "draw_io_linework.hpp"
#include "draw_io_wet.hpp"
#include <algorithm>
#include <cstring>
#include <vector>

namespace Draw {

namespace {

bool HasLinework(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsLinework()) {
            return true;
        }
    }
    return false;
}

} // namespace

Status WriteBorderChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty) {
    std::vector<const Layer*> bordered;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->HasBorder()) {
            bordered.push_back(layer);
        }
    }
    if (bordered.empty() && !even_if_empty) {
        return Status::Success;
    }
    if (!HasLinework(canvas)) {
        if (!IsOk(WriteEmptyLineworkChunk(file))) {
            return Status::IOError;
        }
    }
    if (!HasWetContent(canvas)) {
        if (!IsOk(WriteEmptyWetChunk(file, canvas))) {
            return Status::IOError;
        }
    }

    DrawBorderChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_BORDER_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_BORDER_VERSION;
    hdr.layer_count = static_cast<uint32_t>(bordered.size());
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    for (const Layer* layer : bordered) {
        const BorderEffect& border = layer->Border();
        const Color32 color = border.Color();
        DrawBorderLayerHeader rec{};
        rec.layer_id = layer->Id();
        rec.enabled = border.Enabled() ? 1 : 0;
        rec.color_r = color.r;
        rec.color_g = color.g;
        rec.color_b = color.b;
        rec.color_a = color.a;
        rec.width_px = border.WidthPx();
        rec.hardness = border.Hardness();
        rec.opacity = border.Opacity();
        file.write(reinterpret_cast<const char*>(&rec), sizeof(rec));
    }
    return file.good() ? Status::Success : Status::IOError;
}

Status ReadBorderChunk(std::istream& file, Canvas& out_canvas) {
    DrawBorderChunkHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (file.gcount() == 0) {
        return Status::Success;   // arquivo sem o efeito
    }
    const bool ours = file.gcount() == static_cast<std::streamsize>(sizeof(hdr)) &&
                      std::memcmp(hdr.magic, DRAW_BORDER_MAGIC, sizeof(hdr.magic)) == 0 &&
                      hdr.version == DRAW_BORDER_VERSION;
    if (!ours) {
        // Cauda desconhecida depois do apêndice de umidade: o leitor antigo ignorava; seguir
        // ignorando mantém arquivos com bytes extras abrindo normalmente.
        return Status::Success;
    }
    if (hdr.layer_count > DRAW_BORDER_MAX_LAYERS) {
        return Status::CorruptedData;
    }
    for (uint32_t i = 0; i < hdr.layer_count; ++i) {
        DrawBorderLayerHeader rec{};
        file.read(reinterpret_cast<char*>(&rec), sizeof(rec));
        if (!file.good()) {
            return Status::CorruptedData;
        }
        Layer* layer = out_canvas.FindLayerById(rec.layer_id);
        if (!layer) {
            return Status::CorruptedData;
        }
        BorderEffect border;
        border.SetEnabled(rec.enabled == 1);
        border.SetColor(Color32(rec.color_r, rec.color_g, rec.color_b, rec.color_a));
        border.SetWidthPx(rec.width_px);
        border.SetHardness(rec.hardness);
        border.SetOpacity(rec.opacity);
        layer->SetBorder(border);
    }
    return Status::Success;
}

} // namespace Draw
