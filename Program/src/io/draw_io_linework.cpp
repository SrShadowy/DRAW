#include "draw_io_linework.hpp"
#include "draw_format.hpp"
#include "../core/linework/linework_rasterizer.hpp"
#include <cstring>
#include <vector>

namespace Draw {

Status WriteEmptyLineworkChunk(std::ostream& file) {
    DrawLineworkChunkHeader hdr{};
    std::memcpy(hdr.magic, DRAW_LINEWORK_MAGIC, sizeof(hdr.magic));
    hdr.version = DRAW_LINEWORK_VERSION;
    hdr.layer_count = 0;
    hdr.total_bytes = static_cast<uint32_t>(sizeof(DrawLineworkChunkHeader));
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    return file.good() ? Status::Success : Status::IOError;
}

namespace {

size_t ChunkPayloadBytes(const LineworkModel& model) {
    size_t bytes = sizeof(DrawLineworkLayerHeader);
    for (const LineworkStroke& stroke : model.Strokes()) {
        bytes += sizeof(DrawLineworkStrokeHeader) + stroke.nodes.size() * sizeof(DrawLineworkNode);
    }
    return bytes;
}

bool ValidateLayerForWrite(const LineworkModel& model, size_t& total_nodes) {
    if (model.Strokes().size() > DRAW_LINEWORK_MAX_STROKES) {
        return false;
    }
    for (const LineworkStroke& stroke : model.Strokes()) {
        if (stroke.nodes.empty() || stroke.nodes.size() > DRAW_LINEWORK_MAX_NODES) {
            return false;
        }
        total_nodes += stroke.nodes.size();
        if (total_nodes > DRAW_LINEWORK_MAX_TOTAL_NODES) {
            return false;
        }
    }
    return true;
}

void WriteNode(std::ostream& file, const ControlNode& node) {
    DrawLineworkNode rec{};
    rec.x = node.position.x;
    rec.y = node.position.y;
    rec.pressure = node.pressure;
    rec.weight = node.weight;
    rec.r = node.color.r;
    rec.g = node.color.g;
    rec.b = node.color.b;
    rec.a = node.color.a;
    file.write(reinterpret_cast<const char*>(&rec), sizeof(rec));
}

void WriteStroke(std::ostream& file, const LineworkStroke& stroke) {
    DrawLineworkStrokeHeader hdr{};
    hdr.id = stroke.id;
    if (stroke.is_closed) {
        hdr.flags |= DRAW_LINEWORK_FLAG_CLOSED;
    }
    if (stroke.interpolation == LineworkInterpolation::Linear) {
        hdr.flags |= DRAW_LINEWORK_FLAG_LINEAR;
    }
    hdr.node_count = static_cast<uint32_t>(stroke.nodes.size());
    file.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    for (const ControlNode& node : stroke.nodes) {
        WriteNode(file, node);
    }
}

Status ReadStroke(std::istream& file, LineworkStroke& out, uint32_t& remaining_nodes) {
    DrawLineworkStrokeHeader hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!file.good()) {
        return Status::CorruptedData;
    }
    if (hdr.node_count == 0 || hdr.node_count > DRAW_LINEWORK_MAX_NODES ||
        hdr.node_count > remaining_nodes) {
        return Status::CorruptedData;
    }
    remaining_nodes -= hdr.node_count;

    out.id = hdr.id;
    out.is_closed = (hdr.flags & DRAW_LINEWORK_FLAG_CLOSED) != 0;
    out.interpolation = (hdr.flags & DRAW_LINEWORK_FLAG_LINEAR)
        ? LineworkInterpolation::Linear
        : LineworkInterpolation::Smooth;
    out.nodes.reserve(hdr.node_count);

    for (uint32_t n = 0; n < hdr.node_count; ++n) {
        DrawLineworkNode rec{};
        file.read(reinterpret_cast<char*>(&rec), sizeof(rec));
        if (!file.good()) {
            return Status::CorruptedData;
        }
        ControlNode node;
        node.position = Vec2(rec.x, rec.y);
        node.pressure = rec.pressure;
        node.weight = rec.weight;
        node.color = Color32(rec.r, rec.g, rec.b, rec.a);
        out.nodes.push_back(node);
    }
    return Status::Success;
}

}  // namespace

Status WriteLineworkChunk(std::ostream& file, const Canvas& canvas) {
    std::vector<const Layer*> layers;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsLinework() && layer->Linework()) {
            layers.push_back(layer);
        }
    }
    // Sem camada Linework o arquivo fica byte a byte idêntico ao formato v1.
    if (layers.empty()) {
        return Status::Success;
    }

    size_t total_bytes = sizeof(DrawLineworkChunkHeader);
    size_t total_nodes = 0;
    for (const Layer* layer : layers) {
        const LineworkModel& model = *layer->Linework();
        if (!ValidateLayerForWrite(model, total_nodes)) {
            return Status::InvalidParam;
        }
        total_bytes += ChunkPayloadBytes(model);
    }
    if (total_bytes > DRAW_LINEWORK_MAX_CHUNK_BYTES) {
        return Status::InvalidParam;
    }

    DrawLineworkChunkHeader chunk_hdr{};
    std::memcpy(chunk_hdr.magic, DRAW_LINEWORK_MAGIC, sizeof(chunk_hdr.magic));
    chunk_hdr.version = DRAW_LINEWORK_VERSION;
    chunk_hdr.layer_count = static_cast<uint32_t>(layers.size());
    chunk_hdr.total_bytes = static_cast<uint32_t>(total_bytes);
    file.write(reinterpret_cast<const char*>(&chunk_hdr), sizeof(chunk_hdr));

    for (const Layer* layer : layers) {
        const LineworkModel& model = *layer->Linework();
        DrawLineworkLayerHeader layer_hdr{};
        layer_hdr.layer_id = layer->Id();
        layer_hdr.stroke_count = static_cast<uint32_t>(model.Strokes().size());
        layer_hdr.next_id = model.NextId();
        file.write(reinterpret_cast<const char*>(&layer_hdr), sizeof(layer_hdr));
        for (const LineworkStroke& stroke : model.Strokes()) {
            WriteStroke(file, stroke);
        }
    }
    return file.good() ? Status::Success : Status::IOError;
}

Status ValidateChunkHeader(const DrawLineworkChunkHeader& hdr, size_t layer_count) {
    if (hdr.version != DRAW_LINEWORK_VERSION) {
        return Status::UnsupportedVersion;
    }
    if (hdr.total_bytes < sizeof(DrawLineworkChunkHeader) ||
        hdr.total_bytes > DRAW_LINEWORK_MAX_CHUNK_BYTES ||
        hdr.layer_count > layer_count) {
        return Status::CorruptedData;
    }
    return Status::Success;
}

Status ReadLayerChunk(std::istream& file, Canvas& out_canvas, uint32_t& remaining_nodes) {
    DrawLineworkLayerHeader layer_hdr{};
    file.read(reinterpret_cast<char*>(&layer_hdr), sizeof(layer_hdr));
    if (!file.good() || layer_hdr.stroke_count > DRAW_LINEWORK_MAX_STROKES) {
        return Status::CorruptedData;
    }

    Layer* layer = out_canvas.FindLayerById(layer_hdr.layer_id);
    if (!layer) {
        return Status::CorruptedData;
    }
    // O layer record grava layer_type=1, mas a F8c fazia isso SEM apêndice (pixels achatados).
    // Só a presença deste registro no apêndice autoriza promover a camada a Linework.
    if (!layer->IsLinework()) {
        if (layer->Type() != LayerType::Raster) {
            return Status::CorruptedData;
        }
        layer->PromoteToLinework();
    }
    LineworkModel& model = *layer->Linework();

    size_t index = 0;
    for (uint32_t s = 0; s < layer_hdr.stroke_count; ++s) {
        LineworkStroke stroke;
        const Status status = ReadStroke(file, stroke, remaining_nodes);
        if (!IsOk(status)) {
            return status;
        }
        if (!model.InsertStroke(std::move(stroke), index++)) {
            return Status::CorruptedData;   // id duplicado, inválido ou fora dos limites
        }
    }
    if (layer_hdr.next_id < model.NextId() || layer_hdr.next_id > kLineworkMaxStrokeId) {
        return Status::CorruptedData;
    }
    model.EnsureNextIdAtLeast(layer_hdr.next_id);

    // Os tiles salvos no layer record existem para o leitor antigo (degradação graciosa).
    // Aqui o grid volta a ser derivado do modelo, recortado pelos limites do canvas.
    // Modelo vazio = camada Linework legítima sem traços: NÃO apaga os tiles salvos.
    if (!model.Empty()) {
        RasterizeLineworkInCanvas(model, layer->Grid(), out_canvas.Width(), out_canvas.Height());
    }
    return Status::Success;
}

Status ReadLineworkChunk(std::istream& file, Canvas& out_canvas) {
    DrawLineworkChunkHeader chunk_hdr{};
    file.read(reinterpret_cast<char*>(&chunk_hdr), sizeof(chunk_hdr));
    const std::streamsize got = file.gcount();
    if (got == 0) {
        return Status::Success;   // arquivo v1: nenhum apêndice
    }
    // Trade-off declarado: qualquer cauda >= 1 byte que nao seja o nosso apendice e ERRO, nao
    // ignorada. Isso evita perda silenciosa de tracos quando o magic foi corrompido, MAS significa
    // que um formato futuro com chunk desconhecido exigira negociacao de versao/length antes de
    // poder ser lido por esta versao. Bytes DEPOIS de um apendice valido sao tolerados (ignorados).
    if (got != static_cast<std::streamsize>(sizeof(chunk_hdr)) ||
        std::memcmp(chunk_hdr.magic, DRAW_LINEWORK_MAGIC, sizeof(chunk_hdr.magic)) != 0) {
        return Status::CorruptedData;   // apêndice presente, mas truncado ou estranho
    }
    const Status header_status = ValidateChunkHeader(chunk_hdr, out_canvas.LayerCount());
    if (!IsOk(header_status)) {
        return header_status;
    }
    const std::streamoff begin = file.tellg() - static_cast<std::streamoff>(sizeof(DrawLineworkChunkHeader));

    // Teto GLOBAL de nós, alinhado com ValidateLayerForWrite: o escritor acumula entre camadas,
    // então o leitor também precisa acumular. Resetar aqui recusaria um arquivo que o Save produz.
    uint32_t remaining_nodes = DRAW_LINEWORK_MAX_TOTAL_NODES;
    for (uint32_t i = 0; i < chunk_hdr.layer_count; ++i) {
        const Status status = ReadLayerChunk(file, out_canvas, remaining_nodes);
        if (!IsOk(status)) {
            return status;
        }
    }

    if (file.tellg() - begin != static_cast<std::streamoff>(chunk_hdr.total_bytes)) {
        return Status::CorruptedData;
    }
    return Status::Success;
}

} // namespace Draw
