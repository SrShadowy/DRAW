#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/stroke_session.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"

#include <QApplication>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

int CountNonTransparentPixels(const Layer& layer, int width, int height) {
    int count = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (layer.Grid().GetPixel(x, y).a > 0) {
                ++count;
            }
        }
    }
    return count;
}

void RunStroke(BrushEngine& engine, Canvas& canvas, double x0, double y0, double x1, double y1, int steps) {
    engine.BeginStroke(canvas, StrokePoint(Vec2(x0, y0), 0.8, 0.0, 0.0));
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        const double x = x0 + (x1 - x0) * t;
        const double y = y0 + (y1 - y0) * t;
        engine.UpdateStroke(canvas, StrokePoint(Vec2(x, y), 0.85, 0.0, t * 10.0));
    }
    while (engine.StepCatchUp(canvas)) {
    }
    engine.EndStroke(canvas);
}

void TestPaintModesAndEraser() {
    std::cout << "[Teste 1] Testando modos de pincel (Color, BinaryPen, Marker, Brush, WaterColor, Smudge, Blur, Eraser)..." << std::endl;
    Canvas canvas(160, 160, 300.0);
    BrushEngine engine;
    engine.SetActiveColor(Color32(220, 40, 40, 255));
    engine.SetStabilizerLevel(0);

    const BrushPaintMode draw_modes[] = {
        BrushPaintMode::Color,
        BrushPaintMode::BinaryPen,
        BrushPaintMode::Marker,
        BrushPaintMode::Brush,
        BrushPaintMode::WaterColor
    };

    for (size_t i = 0; i < 5; ++i) {
        BrushParams params;
        params.mode = draw_modes[i];
        params.size = 18.0;
        params.density = 0.85;
        params.hardness = (draw_modes[i] == BrushPaintMode::BinaryPen) ? 1.0 : 0.7;
        params.color_blending = 0.5;
        params.dilution = (draw_modes[i] == BrushPaintMode::WaterColor) ? 0.6 : 0.1;
        engine.SetParams(params);
        const double y = 25.0 + static_cast<double>(i) * 24.0;
        RunStroke(engine, canvas, 20.0, y, 130.0, y, 12);
    }

    const int before_fx = CountNonTransparentPixels(*canvas.ActiveLayer(), 160, 160);
    assert(before_fx > 500);

    // BinaryPen deve produzir borda opaca sem semitransparência na linha 2 (y = 49)
    const Color32 binary_px = canvas.ActiveLayer()->Grid().GetPixel(75, 49);
    assert(binary_px.a == 255);

    // F13: o dedo arrasta tinta INCLUINDO alfa (agents/15_smudge_finger_spec.md): pode espalhar
    // para o transparente e diluir ate sumir, mas nunca pinta fora do alcance do traco.
    // Direcao, mistura e degrade sao validados por test_smudge_direction.cpp.
    std::vector<Color32> before_smudge;
    for (int y = 0; y < 160; ++y) {
        for (int x = 0; x < 160; ++x) {
            before_smudge.push_back(canvas.ActiveLayer()->Grid().GetPixel(x, y));
        }
    }
    BrushParams smudge;
    smudge.mode = BrushPaintMode::Smudge;
    smudge.size = 16.0;
    smudge.density = 0.8;
    engine.SetParams(smudge);
    RunStroke(engine, canvas, 75.0, 20.0, 75.0, 110.0, 10);
    // Traco vertical em x=75, y 20..110, raio 8 (+1 de anti-aliasing).
    int changed = 0;
    for (int y = 0; y < 160; ++y) {
        for (int x = 0; x < 160; ++x) {
            if (canvas.ActiveLayer()->Grid().GetPixel(x, y) != before_smudge[y * 160 + x]) {
                ++changed;
                assert(x >= 66 && x <= 84 && y >= 11 && y <= 119);
            }
        }
    }
    assert(changed > 0);

    BrushParams blur;
    blur.mode = BrushPaintMode::Blur;
    blur.size = 16.0;
    blur.density = 0.8;
    engine.SetParams(blur);
    RunStroke(engine, canvas, 30.0, 25.0, 110.0, 25.0, 10);

    BrushParams eraser;
    eraser.mode = BrushPaintMode::Eraser;
    eraser.size = 24.0;
    eraser.density = 1.0;
    engine.SetParams(eraser);
    RunStroke(engine, canvas, 20.0, 25.0, 130.0, 25.0, 12);

    const int after_erase = CountNonTransparentPixels(*canvas.ActiveLayer(), 160, 160);
    assert(after_erase < before_fx);
}

void TestStabilizerAndStrokeSessionReplay(const std::string& dir_path) {
    std::cout << "[Teste 2] Testando Estabilizador e Save/Load/ReplayStrokeSession..." << std::endl;
    StrokeSession session;
    session.canvas_width = 128;
    session.canvas_height = 128;

    RecordedStroke stroke;
    stroke.color = Color32(25, 140, 230, 255);
    stroke.params.mode = BrushPaintMode::Color;
    stroke.params.size = 14.0;
    stroke.params.stabilizer = StabilizerLevel::S7;
    for (int i = 0; i <= 15; ++i) {
        const double d = 15.0 + static_cast<double>(i) * 6.0;
        stroke.points.push_back(StrokePoint(Vec2(d, d), 0.75, 0.0, static_cast<double>(i) * 4.0));
    }
    session.strokes.push_back(stroke);

    const std::string session_path = dir_path + "/stroke_session.drawstrk";
    assert(SaveStrokeSession(session_path, session));

    StrokeSession loaded;
    assert(LoadStrokeSession(session_path, loaded));
    assert(loaded.canvas_width == 128);
    assert(loaded.canvas_height == 128);
    assert(loaded.strokes.size() == 1);
    assert(loaded.strokes[0].points.size() == stroke.points.size());

    Canvas c1(128, 128, 300.0);
    Canvas c2(128, 128, 300.0);
    BrushEngine e1;
    BrushEngine e2;
    assert(ReplayStrokeSession(session, c1, e1));
    assert(ReplayStrokeSession(loaded, c2, e2));

    assert(CountNonTransparentPixels(*c1.ActiveLayer(), 128, 128) > 100);
    for (int y = 0; y < 128; y += 3) {
        for (int x = 0; x < 128; x += 3) {
            assert(c1.ActiveLayer()->Grid().GetPixel(x, y) == c2.ActiveLayer()->Grid().GetPixel(x, y));
        }
    }
}

void TestBrushManagerPresetPersistence(const QString& dir_path) {
    std::cout << "[Teste 3] Testando BrushManager SaveToDisk/LoadFromDisk..." << std::endl;
    qputenv("XDG_DATA_HOME", (dir_path + "/xdg_mgr1").toUtf8());
    qputenv("LOCALAPPDATA", (dir_path + "/xdg_mgr1").toUtf8());  // Windows (BrushManager)
    BrushManager mgr;
    const size_t initial_count = mgr.PresetCount();
    assert(initial_count > 0);

    BrushPreset custom;
    custom.id = "custom_test_ink";
    custom.name = "Caneta Teste";
    custom.category = "Custom";
    custom.params.mode = BrushPaintMode::Marker;
    custom.params.size = 32.0;
    custom.params.hardness = 0.65;
    const size_t idx = mgr.AddPreset(custom);
    assert(mgr.PresetCount() == initial_count + 1);
    assert(mgr.GetPreset(idx)->name == "Caneta Teste");

    const std::string preset_file = (dir_path + "/brushes.json").toStdString();
    mgr.SaveToDisk(preset_file);

    qputenv("XDG_DATA_HOME", (dir_path + "/xdg_mgr2").toUtf8());
    qputenv("LOCALAPPDATA", (dir_path + "/xdg_mgr2").toUtf8());  // Windows (BrushManager)
    BrushManager reloaded;
    reloaded.LoadFromDisk(preset_file);
    assert(reloaded.PresetCount() == initial_count + 1);
    const BrushPreset* loaded_preset = reloaded.GetPreset(initial_count);
    assert(loaded_preset != nullptr);
    assert(loaded_preset->id == "custom_test_ink");
    assert(loaded_preset->params.size == 32.0);
}

void TestTaperedStrokeTransparencyOverBackground() {
    std::cout << "[Teste 4] Testando traço com terminação suave sem contaminação branca sobre fundo colorido..." << std::endl;
    Canvas canvas(128, 128, 72.0);
    canvas.SetPaperColor(Color32(255, 255, 255, 255));

    // Camada 0: Fundo marrom pele (87, 51, 36)
    Layer* layer0 = canvas.ActiveLayer();
    layer0->SetName("Pele");
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 128; ++x) {
            layer0->Grid().SetPixel(x, y, Color32(87, 51, 36, 255));
        }
    }

    // Camada 1: Lineart transparente
    LayerPtr layer1 = canvas.AddLayer("Lineart", LayerType::Raster);
    canvas.SetActiveLayerIndex(1);

    BrushEngine engine;
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.SetStabilizerLevel(0);

    BrushParams params;
    params.mode = BrushPaintMode::Brush;
    params.size = 20.0;
    params.density = 1.0;
    params.hardness = 0.7;
    params.color_blending = 0.6;
    params.dilution = 0.3;
    params.persistence = 0.7;
    params.spacing = 0.08;
    engine.SetParams(params);

    // Traço suave cuja pressão diminui gradualmente simulando a terminação/fade
    engine.BeginStroke(canvas, StrokePoint(Vec2(20.0, 50.0), 1.0, 0.0, 0.0));
    for (int i = 1; i <= 30; ++i) {
        double t = static_cast<double>(i) / 30.0;
        double p = std::max(0.05, 1.0 - t);
        engine.UpdateStroke(canvas, StrokePoint(Vec2(20.0 + t * 40.0, 50.0), p, 0.0, t));
    }
    while (engine.StepCatchUp(canvas)) {}
    engine.EndStroke(canvas);

    // Na camada 1, nenhum pixel deve ter contaminação esbranquiçada (R, G, B devem ser 0)
    int found_pixels = 0;
    for (int y = 40; y <= 60; ++y) {
        for (int x = 20; x <= 70; ++x) {
            Color32 px = layer1->Grid().GetPixel(x, y);
            if (px.a > 0) {
                ++found_pixels;
                assert(px.r == 0);
                assert(px.g == 0);
                assert(px.b == 0);
            }
        }
    }
    assert(found_pixels > 50);

    // Na composição de todas as camadas, as cores devem ser marrom escuro puro,
    // sem canais aumentando além da cor da pele (sem halo branco/cinza)
    Renderer renderer(2);
    std::vector<Color32> comp_buf(Tile::PIXEL_COUNT, Color32::Transparent());
    TileSurface surf;
    surf.data = reinterpret_cast<uint8_t*>(comp_buf.data());
    surf.bytes_per_line = Tile::SIZE * sizeof(Color32);
    surf.width = Tile::SIZE;
    surf.height = Tile::SIZE;
    surf.premultiplied = false;

    renderer.CompositeTile(canvas, 0, 0, surf);
    for (int y = 40; y <= 60; ++y) {
        for (int x = 20; x <= 70; ++x) {
            Color32 lpx = layer1->Grid().GetPixel(x, y);
            if (lpx.a > 0) {
                Color32 cpx = comp_buf[y * Tile::SIZE + x];
                assert(cpx.r <= 87);
                assert(cpx.g <= 51);
                assert(cpx.b <= 36);
            }
        }
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_dir;
    assert(temp_dir.isValid());
    qputenv("HOME", temp_dir.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_dir.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_dir.path().toUtf8());  // Windows (BrushManager)

    QApplication app(argc, argv);

    TestPaintModesAndEraser();
    TestStabilizerAndStrokeSessionReplay(temp_dir.path().toStdString());
    TestBrushManagerPresetPersistence(temp_dir.path());
    TestTaperedStrokeTransparencyOverBackground();

    std::cout << "Todos os testes de BrushPipeline passaram com sucesso!" << std::endl;
    return 0;
}
