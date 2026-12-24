#include "stroke_session.hpp"
#include "brush_engine.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <fstream>
#include <cstring>

namespace Draw {

static constexpr char kStrokeMagic[8] = {'D', 'R', 'A', 'W', 'S', 'T', 'R', 'K'};
static constexpr uint32_t kStrokeVersion = 1;

bool SaveStrokeSession(const std::string& filepath, const StrokeSession& session) {
    std::ofstream out(filepath, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }

    out.write(kStrokeMagic, sizeof(kStrokeMagic));
    out.write(reinterpret_cast<const char*>(&kStrokeVersion), sizeof(kStrokeVersion));

    uint32_t w = session.canvas_width;
    uint32_t h = session.canvas_height;
    out.write(reinterpret_cast<const char*>(&w), sizeof(w));
    out.write(reinterpret_cast<const char*>(&h), sizeof(h));

    uint8_t paper[4] = {session.paper_color.r, session.paper_color.g, session.paper_color.b, session.paper_color.a};
    out.write(reinterpret_cast<const char*>(paper), sizeof(paper));

    uint32_t stroke_count = static_cast<uint32_t>(session.strokes.size());
    out.write(reinterpret_cast<const char*>(&stroke_count), sizeof(stroke_count));

    for (const auto& stroke : session.strokes) {
        uint8_t mode = static_cast<uint8_t>(stroke.params.mode);
        out.write(reinterpret_cast<const char*>(&mode), sizeof(mode));

        double dvals[9] = {
            stroke.params.size,
            stroke.params.min_size_ratio,
            stroke.params.density,
            stroke.params.min_density_ratio,
            stroke.params.hardness,
            stroke.params.color_blending,
            stroke.params.dilution,
            stroke.params.persistence,
            stroke.params.spacing
        };
        out.write(reinterpret_cast<const char*>(dvals), sizeof(dvals));

        int32_t stab = static_cast<int32_t>(stroke.params.stabilizer);
        out.write(reinterpret_cast<const char*>(&stab), sizeof(stab));

        uint8_t col[4] = {stroke.color.r, stroke.color.g, stroke.color.b, stroke.color.a};
        out.write(reinterpret_cast<const char*>(col), sizeof(col));

        int32_t target_layer = stroke.target_layer_id;
        out.write(reinterpret_cast<const char*>(&target_layer), sizeof(target_layer));

        uint32_t pt_count = static_cast<uint32_t>(stroke.points.size());
        out.write(reinterpret_cast<const char*>(&pt_count), sizeof(pt_count));

        for (const auto& pt : stroke.points) {
            double pvals[6] = {
                pt.pos.x,
                pt.pos.y,
                pt.pressure,
                pt.tilt,
                pt.azimuth,
                pt.timestamp
            };
            out.write(reinterpret_cast<const char*>(pvals), sizeof(pvals));
        }
    }

    return out.good();
}

bool LoadStrokeSession(const std::string& filepath, StrokeSession& session) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    char magic[8];
    in.read(magic, sizeof(magic));
    if (std::memcmp(magic, kStrokeMagic, sizeof(magic)) != 0) {
        return false;
    }

    uint32_t version = 0;
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version != kStrokeVersion) {
        return false;
    }

    in.read(reinterpret_cast<char*>(&session.canvas_width), sizeof(session.canvas_width));
    in.read(reinterpret_cast<char*>(&session.canvas_height), sizeof(session.canvas_height));

    uint8_t paper[4];
    in.read(reinterpret_cast<char*>(paper), sizeof(paper));
    session.paper_color = Color32(paper[0], paper[1], paper[2], paper[3]);

    uint32_t stroke_count = 0;
    in.read(reinterpret_cast<char*>(&stroke_count), sizeof(stroke_count));
    session.strokes.clear();
    session.strokes.reserve(stroke_count);

    for (uint32_t s = 0; s < stroke_count; ++s) {
        RecordedStroke stroke;
        uint8_t mode = 0;
        in.read(reinterpret_cast<char*>(&mode), sizeof(mode));
        stroke.params.mode = static_cast<BrushPaintMode>(mode);

        double dvals[9];
        in.read(reinterpret_cast<char*>(dvals), sizeof(dvals));
        stroke.params.size = dvals[0];
        stroke.params.min_size_ratio = dvals[1];
        stroke.params.density = dvals[2];
        stroke.params.min_density_ratio = dvals[3];
        stroke.params.hardness = dvals[4];
        stroke.params.color_blending = dvals[5];
        stroke.params.dilution = dvals[6];
        stroke.params.persistence = dvals[7];
        stroke.params.spacing = dvals[8];

        int32_t stab = 0;
        in.read(reinterpret_cast<char*>(&stab), sizeof(stab));
        stroke.params.stabilizer = static_cast<StabilizerLevel>(stab);

        uint8_t col[4];
        in.read(reinterpret_cast<char*>(col), sizeof(col));
        stroke.color = Color32(col[0], col[1], col[2], col[3]);

        in.read(reinterpret_cast<char*>(&stroke.target_layer_id), sizeof(stroke.target_layer_id));

        uint32_t pt_count = 0;
        in.read(reinterpret_cast<char*>(&pt_count), sizeof(pt_count));
        stroke.points.reserve(pt_count);

        for (uint32_t p = 0; p < pt_count; ++p) {
            double pvals[6];
            in.read(reinterpret_cast<char*>(pvals), sizeof(pvals));
            stroke.points.emplace_back(Vec2(pvals[0], pvals[1]), pvals[2], pvals[3], pvals[4], pvals[5]);
        }

        session.strokes.push_back(std::move(stroke));
    }

    return in.good() || in.eof();
}

bool ReplayStrokeSession(const StrokeSession& session, Canvas& canvas, BrushEngine& engine) {
    if (session.canvas_width > 0 && session.canvas_height > 0) {
        canvas.Resize(session.canvas_width, session.canvas_height);
    }
    canvas.SetPaperColor(session.paper_color);

    if (canvas.LayerCount() == 0) {
        canvas.AddLayer(TranslateUiText("Draw::UiText", "Camada 1"), LayerType::Raster);
    }

    for (const auto& stroke : session.strokes) {
        if (stroke.points.empty()) {
            continue;
        }

        if (stroke.target_layer_id >= 0) {
            size_t idx = canvas.FindLayerIndexById(stroke.target_layer_id);
            if (idx < canvas.LayerCount()) {
                canvas.SetActiveLayerIndex(idx);
            }
        }

        engine.SetParams(stroke.params);
        engine.SetActiveColor(stroke.color);
        engine.SetStabilizerLevel(static_cast<int>(stroke.params.stabilizer));

        engine.BeginStroke(canvas, stroke.points[0]);
        for (size_t i = 1; i < stroke.points.size(); ++i) {
            engine.UpdateStroke(canvas, stroke.points[i]);
        }
        engine.EndStroke(canvas);
    }

    return true;
}

} // namespace Draw
