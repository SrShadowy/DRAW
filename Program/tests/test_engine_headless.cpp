#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/brush/stroke_session.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/selection/selection.hpp"
#include "../src/filters/filter_runner.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/file_manager.hpp"
#include "../src/io/image_exporter.hpp"
#include "../src/io/sai2_reader.hpp"
#include "../src/io/sai2_writer.hpp"
#include "../src/render/renderer.hpp"

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <vector>

using namespace Draw;
namespace fs = std::filesystem;

namespace {

constexpr int32_t kCanvasDim = 256;
constexpr double kCanvasDpi = 300.0;
constexpr int kTipDim = 16;
constexpr int kRgbaChannels = 4;

void TestCoreTransactionHistoryAndSelection() {
    std::cout << "[1/5] Core + Transaction + History + Selection..." << std::endl;
    Canvas canvas(kCanvasDim, kCanvasDim, kCanvasDpi);
    HistoryManager history;
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);

    Selection sel;
    sel.SelectRect(RectI(16, 16, 64, 64));
    assert(sel.HasSelection());
    assert(sel.IsSelected(32, 32));
    assert(!sel.IsSelected(4, 4));

    {
        DocumentTransaction tx(canvas, history, "Pintura Headless");
        tx.TouchPixel(layer->Id(), 32, 32);
        layer->Grid().SetPixel(32, 32, Color32(220, 40, 20, 255));
        tx.Commit();
    }
    assert(layer->Grid().GetPixel(32, 32) == Color32(220, 40, 20, 255));
    assert(history.Undo(canvas));
    assert(canvas.TotalMemoryBytes() == 0);
    assert(history.Redo(canvas));
    assert(layer->Grid().GetPixel(32, 32) == Color32(220, 40, 20, 255));
}

void TestBrushTipEngineDeterminismAndJson(const fs::path& tmp_dir) {
    std::cout << "[2/5] BrushTip::FromRgba8 + BrushEngine Determinism + BrushManager JSON..." << std::endl;
    std::vector<uint8_t> rgba(static_cast<size_t>(kTipDim * kTipDim * kRgbaChannels), 0);
    for (int y = 0; y < kTipDim; ++y) {
        for (int x = 0; x < kTipDim; ++x) {
            const size_t idx = static_cast<size_t>(y * kTipDim + x) * kRgbaChannels;
            const bool inside = (x >= 2 && x < kTipDim - 2 && y >= 2 && y < kTipDim - 2);
            const uint8_t lum = inside ? 0u : 255u;
            const uint8_t alpha = inside ? 255u : 0u;
            rgba[idx + 0] = lum;
            rgba[idx + 1] = lum;
            rgba[idx + 2] = lum;
            rgba[idx + 3] = alpha;
        }
    }
    BrushTipPtr tip = BrushTip::FromRgba8(rgba.data(), kTipDim, kTipDim, "headless_tip");
    assert(tip != nullptr);
    assert(tip->Width() == kTipDim && tip->Height() == kTipDim);
    assert(tip->Sample(0.0, 0.0) > 0.9);
    assert(tip->Sample(0.95, 0.95) < 0.1);

    StrokeSession session;
    session.canvas_width = kCanvasDim;
    session.canvas_height = kCanvasDim;
    RecordedStroke stroke;
    stroke.params.mode = BrushPaintMode::Color;
    stroke.params.size = 18.0;
    stroke.params.density = 0.85;
    stroke.params.spacing = 0.1;
    stroke.params.custom_tip = tip;
    stroke.color = Color32(30, 90, 200, 255);
    stroke.target_layer_id = 1;
    stroke.points = {
        StrokePoint(Vec2(40.0, 40.0), 0.5, 0.0, 0.0, 1.0),
        StrokePoint(Vec2(120.0, 96.0), 0.9, 0.0, 0.0, 8.0),
        StrokePoint(Vec2(200.0, 140.0), 0.4, 0.0, 0.0, 16.0),
    };
    session.strokes.push_back(stroke);

    Canvas c1(kCanvasDim, kCanvasDim, kCanvasDpi);
    Canvas c2(kCanvasDim, kCanvasDim, kCanvasDpi);
    BrushEngine e1;
    BrushEngine e2;
    ReplayStrokeSession(session, c1, e1);
    ReplayStrokeSession(session, c2, e2);

    const Tile* t1 = c1.ActiveLayer()->Grid().GetTile(0, 0);
    const Tile* t2 = c2.ActiveLayer()->Grid().GetTile(0, 0);
    assert(t1 != nullptr && t2 != nullptr);
    for (int i = 0; i < Tile::SIZE * Tile::SIZE; ++i) {
        assert(t1->Data()[i] == t2->Data()[i]);
    }

    BrushManager::SetConfigDirectory((tmp_dir / "cfg").string());
    BrushManager mgr;
    const size_t base_count = mgr.PresetCount();
    BrushPreset custom;
    custom.id = "headless_marker";
    custom.name = "Headless Marker";
    custom.category = "Headless";
    custom.params.mode = BrushPaintMode::Marker;
    custom.params.size = 24.5;
    custom.params.roundness = 0.75;
    mgr.AddPreset(custom);

    const std::string json_path = (tmp_dir / "custom_brushes.json").string();
    mgr.SaveToDisk(json_path);

    BrushManager::SetConfigDirectory((tmp_dir / "cfg2").string());
    BrushManager reloaded;
    assert(reloaded.PresetCount() == base_count);
    reloaded.LoadFromDisk(json_path);
    assert(reloaded.PresetCount() == base_count + 1);
    const BrushPreset* rp = reloaded.GetPreset(base_count);
    assert(rp != nullptr && rp->id == "headless_marker" && rp->params.size == 24.5);
    assert(rp->params.roundness == 0.75);
}

void TestRendererAndFilters() {
    std::cout << "[3/5] Renderer::CompositeRect + FilterRunner..." << std::endl;
    Canvas canvas(kCanvasDim, kCanvasDim, kCanvasDpi);
    canvas.SetPaperColor(Color32(240, 242, 245, 255));
    Layer* layer = canvas.ActiveLayer();
    for (int y = 20; y < 80; ++y) {
        for (int x = 20; x < 80; ++x) {
            layer->Grid().SetPixel(x, y, Color32(100, 120, 140, 255));
        }
    }

    HistoryManager history;
    std::unordered_map<uint64_t, TilePtr> base_tiles;
    FilterRunner::CaptureLayerTiles(canvas, *layer, base_tiles);
    std::vector<std::pair<int32_t, int32_t>> dirty;
    {
        DocumentTransaction tx(canvas, history, "Filtro Brilho");
        FilterRunner::ApplyBrightnessContrast(canvas, *layer, 30, 10, base_tiles, dirty);
        tx.CaptureOldTiles(layer->Id(), base_tiles);
        tx.Commit();
    }
    const Color32 brightened = layer->Grid().GetPixel(50, 50);
    assert(brightened.r > 100);
    assert(history.Undo(canvas));
    assert(layer->Grid().GetPixel(50, 50) == Color32(100, 120, 140, 255));

    const RasterImageBuffer rendered = ImageExporter::RenderToRgba(canvas, false);
    assert(rendered.width == kCanvasDim && rendered.height == kCanvasDim);
    const size_t bg_idx = static_cast<size_t>(5 * kCanvasDim + 5) * kRgbaChannels;
    assert(rendered.rgba8888[bg_idx + 3] == 0);
    const size_t fg_idx = static_cast<size_t>(50 * kCanvasDim + 50) * kRgbaChannels;
    assert(rendered.rgba8888[fg_idx + 0] == 100 && rendered.rgba8888[fg_idx + 2] == 140 && rendered.rgba8888[fg_idx + 3] == 255);
}

void TestDrawIoSai2AndHeadlessRasterCodecs(const fs::path& tmp_dir) {
    std::cout << "[4/5] DrawIO (zlib) + Sai2 + BMP/PPM Qt-free round-trip..." << std::endl;
    Canvas src(128, 128, kCanvasDpi);
    src.SetPaperColor(Color32(250, 250, 250, 255));
    Layer* layer = src.ActiveLayer();
    layer->Grid().SetPixel(10, 20, Color32(18, 52, 86, 255));
    layer->Grid().SetPixel(64, 64, Color32(200, 100, 50, 255));

    const std::string draw_path = (tmp_dir / "scene.draw").string();
    assert(IsOk(DrawIO::Save(draw_path, src)));
    Canvas dst_draw(1, 1);
    assert(IsOk(DrawIO::Load(draw_path, dst_draw)));
    assert(dst_draw.Width() == 128 && dst_draw.Height() == 128);
    assert(dst_draw.GetLayer(0)->Grid().GetPixel(10, 20) == Color32(18, 52, 86, 255));

    const std::string sai2_path = (tmp_dir / "scene.sai2").string();
    assert(IsOk(Sai2Writer::SaveToFile(sai2_path, src)));
    Canvas dst_sai2(1, 1);
    Sai2Reader sai2_reader;
    assert(IsOk(sai2_reader.LoadFromFile(sai2_path, dst_sai2)));
    assert(dst_sai2.Width() == 128 && dst_sai2.Height() == 128);
    assert(dst_sai2.GetLayer(0)->Grid().GetPixel(64, 64) == Color32(200, 100, 50, 255));

    FileManager fm;
    const std::string bmp_path = (tmp_dir / "out.bmp").string();
    const std::string ppm_path = (tmp_dir / "out.ppm").string();
    assert(IsOk(fm.SaveDocument(bmp_path, src)));
    assert(IsOk(fm.SaveDocument(ppm_path, src)));

    Canvas bmp_canvas(1, 1);
    Canvas ppm_canvas(1, 1);
    assert(IsOk(fm.OpenDocument(bmp_path, bmp_canvas)));
    assert(IsOk(fm.OpenDocument(ppm_path, ppm_canvas)));
    assert(bmp_canvas.Width() == 128 && bmp_canvas.GetLayer(0)->Grid().GetPixel(64, 64) == Color32(200, 100, 50, 255));
    assert(ppm_canvas.Width() == 128 && ppm_canvas.GetLayer(0)->Grid().GetPixel(10, 20) == Color32(18, 52, 86, 255));
}

} // namespace

int main(int, char**) {
    std::cout << "=== DRAW Studio: Suite Headless C++20 Puro (Zero Qt) ===" << std::endl;
    const fs::path tmp_dir = fs::temp_directory_path() / "draw_engine_headless_test";
    std::error_code ec;
    fs::remove_all(tmp_dir, ec);
    fs::create_directories(tmp_dir, ec);

    TestCoreTransactionHistoryAndSelection();
    TestBrushTipEngineDeterminismAndJson(tmp_dir);
    TestRendererAndFilters();
    TestDrawIoSai2AndHeadlessRasterCodecs(tmp_dir);

    std::cout << "[5/5] Limpeza..." << std::endl;
    fs::remove_all(tmp_dir, ec);
    std::cout << "\nTODOS OS TESTES HEADLESS DE ENGINE PURA (0 QT) PASSARAM!" << std::endl;
    return 0;
}
