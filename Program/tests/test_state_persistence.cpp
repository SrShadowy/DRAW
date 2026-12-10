#include "../src/io/brush_state_store.hpp"
#include "../src/io/layout_state_io.hpp"
#include "../src/ui/tool_panels/tool_palette.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/workspace/workspace_layout_store.hpp"
#include <QApplication>
#include <QStandardPaths>
#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace Draw;

namespace {

struct TempDirGuard {
    std::filesystem::path dir;
    explicit TempDirGuard(const std::string& name) {
        dir = std::filesystem::temp_directory_path() /
              ("draw_test_" + name + "_" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(dir);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

void AssertNear(double a, double b, double eps = 1e-4) {
    if (std::abs(a - b) > eps) {
        std::cerr << "AssertNear failed: actual=" << a << " expected=" << b << '\n';
        assert(std::abs(a - b) <= eps);
    }
}

void TestBrushStateStoreO1AndHistory() {
    TempDirGuard tmp("brush_o1");
    const std::string db_path = (tmp.dir / "draw_tools.bin").string();

    {
        BrushStateStore store;
        assert(store.Open(db_path));

        BrushParams pen;
        pen.mode = BrushPaintMode::Color;
        pen.size = 42.5;
        pen.hardness = 0.35;
        pen.density = 0.80;
        pen.follow_direction = true;

        const uint64_t k_pen = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen));
        const uint64_t k_eraser = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Eraser));
        const uint64_t k_preset = BrushStateStore::PresetKey("builtin_water");

        for (int i = 1; i <= 12; ++i) {
            pen.size = 10.0 + i * 2.5;
            assert(store.SaveState(k_pen, BrushStateStore::FromBrushParams(k_pen, pen)));
        }

        BrushParams eraser;
        eraser.mode = BrushPaintMode::Eraser;
        eraser.size = 88.0;
        eraser.hardness = 0.65;
        assert(store.SaveState(k_eraser, BrushStateStore::FromBrushParams(k_eraser, eraser)));

        BrushParams water;
        water.mode = BrushPaintMode::WaterColor;
        water.size = 54.0;
        water.dilution = 0.72;
        assert(store.SaveState(k_preset, BrushStateStore::FromBrushParams(k_preset, water)));
    }

    BrushStateStore reloaded;
    assert(reloaded.Open(db_path));
    assert(reloaded.SlotCount() == 3);

    BrushStateRecord rec{};
    assert(reloaded.LoadLatest(BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen)), rec));
    BrushParams restored_pen;
    BrushStateStore::ApplyToBrushParams(rec, restored_pen);
    AssertNear(restored_pen.size, 40.0);
    AssertNear(restored_pen.hardness, 0.35);
    AssertNear(restored_pen.density, 0.80);
    assert(restored_pen.follow_direction);

    const auto hist = reloaded.LoadHistory(
        BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen)), 10);
    assert(hist.size() == 10);
    AssertNear(hist.front().size, 40.0);
    AssertNear(hist.back().size, 17.5);

    assert(reloaded.LoadLatest(BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Eraser)), rec));
    AssertNear(rec.size, 88.0);
    assert(reloaded.LoadLatest(BrushStateStore::PresetKey("builtin_water"), rec));
    AssertNear(rec.size, 54.0);
    AssertNear(rec.dilution, 0.72);
}

// Densidade 0 gravada (roda sobre o slider, F15) nao pode deixar o pincel mudo ao reabrir:
// o valor que o chamador trouxe (padrao) vence. Densidade valida continua sendo restaurada.
void TestZeroDensityRecordKeepsDefault() {
    BrushParams broken;
    broken.density = 0.0;
    broken.hardness = 0.07;
    const BrushStateRecord rec = BrushStateStore::FromBrushParams(1, broken);

    BrushParams restored;
    restored.density = 1.0;
    BrushStateStore::ApplyToBrushParams(rec, restored);
    AssertNear(restored.density, 1.0);
    AssertNear(restored.hardness, 0.07);   // o resto do registro continua valendo

    BrushParams partial;
    partial.density = 0.25;
    BrushParams target;
    BrushStateStore::ApplyToBrushParams(BrushStateStore::FromBrushParams(1, partial), target);
    AssertNear(target.density, 0.25);
}

void TestBrushStateStoreCompactionAtCap() {
    TempDirGuard tmp("brush_compact");
    const std::string db_path = (tmp.dir / "draw_tools.bin").string();
    const uint64_t cap = 16ull * 1024ull;

    BrushStateStore store;
    assert(store.Open(db_path, cap));

    const uint64_t k_pen = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen));
    const uint64_t k_eraser = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Eraser));
    const uint64_t k_air = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Airbrush));

    for (int i = 1; i <= 250; ++i) {
        BrushParams p;
        p.size = 5.0 + i;
        assert(store.SaveState(k_pen, BrushStateStore::FromBrushParams(k_pen, p)));
        if (i % 2 == 0) {
            p.size = 20.0 + i;
            assert(store.SaveState(k_eraser, BrushStateStore::FromBrushParams(k_eraser, p)));
        }
        if (i % 5 == 0) {
            p.size = 30.0 + i;
            assert(store.SaveState(k_air, BrushStateStore::FromBrushParams(k_air, p)));
        }
    }

    assert(store.FileSizeBytes() <= cap);
    assert(std::filesystem::file_size(db_path) <= cap);

    BrushStateRecord rec{};
    assert(store.LoadLatest(k_pen, rec));
    AssertNear(rec.size, 255.0);
    assert(store.LoadLatest(k_eraser, rec));
    AssertNear(rec.size, 270.0);
    assert(store.LoadLatest(k_air, rec));
    AssertNear(rec.size, 280.0);

    const auto pen_hist_before = store.LoadHistory(k_pen, 50);
    assert(pen_hist_before.size() >= kDefaultBrushHistoryPerKey);
    assert(store.Compact(kDefaultBrushHistoryPerKey));
    const auto pen_hist = store.LoadHistory(k_pen, 20);
    assert(pen_hist.size() == kDefaultBrushHistoryPerKey);
    AssertNear(pen_hist.front().size, 255.0);
}

void TestBrushStateStoreCrcCorruptionFallback() {
    TempDirGuard tmp("brush_crc");
    const std::string db_path = (tmp.dir / "draw_tools.bin").string();
    const uint64_t k_pen = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen));

    {
        BrushStateStore store;
        assert(store.Open(db_path));

        BrushParams p1;
        p1.size = 25.0;
        assert(store.SaveState(k_pen, BrushStateStore::FromBrushParams(k_pen, p1)));

        BrushParams p2;
        p2.size = 99.0;
        assert(store.SaveState(k_pen, BrushStateStore::FromBrushParams(k_pen, p2)));
    }

    const uint64_t fsz = std::filesystem::file_size(db_path);
    assert(fsz >= sizeof(BrushStateRecord));
    {
        std::fstream corrupt(db_path, std::ios::in | std::ios::out | std::ios::binary);
        assert(corrupt.is_open());
        // Corrompe campo float do último registro sem alterar o header do arquivo
        corrupt.seekp(static_cast<std::streamoff>(fsz - 24), std::ios::beg);
        const uint32_t bad = 0xDEADBEEFu;
        corrupt.write(reinterpret_cast<const char*>(&bad), sizeof(bad));
    }

    BrushStateStore reopened;
    assert(reopened.Open(db_path));
    BrushStateRecord rec{};
    assert(reopened.LoadLatest(k_pen, rec));
    AssertNear(rec.size, 25.0);
}

void TestLayoutStateIORoundTripAndCrc() {
    TempDirGuard tmp("layout_io");
    const std::string layout_path = (tmp.dir / "draw_layout.bin").string();

    LayoutSnapshot in;
    in.win_x = 120;
    in.win_y = 85;
    in.win_w = 1680;
    in.win_h = 1020;
    in.maximized = 1;
    in.color_tab_index = 2;
    in.active_tool_id = static_cast<uint8_t>(ToolId::Brush);
    in.active_category = static_cast<uint8_t>(ToolCategory::Brush);
    in.stabilizer_level = 9;
    in.transparent_active = 1;
    in.dock_layer_width = 345;
    in.dock_tool_width = 278;
    in.dock_color_width = 310;
    in.dock_scratchpad_width = 278;
    in.primary_color_rgba = 0xFF112233u;
    in.secondary_color_rgba = 0xFF445566u;
    in.active_preset_id = "builtin_water";
    in.qt_geometry = {1, 2, 3, 4, 5};
    in.qt_window_state = {9, 8, 7, 6};

    assert(LayoutStateIO::Save(layout_path, in));

    LayoutSnapshot out;
    assert(LayoutStateIO::Load(layout_path, out));
    assert(out.win_x == in.win_x);
    assert(out.win_y == in.win_y);
    assert(out.win_w == in.win_w);
    assert(out.win_h == in.win_h);
    assert(out.maximized == in.maximized);
    assert(out.color_tab_index == in.color_tab_index);
    assert(out.active_tool_id == in.active_tool_id);
    assert(out.active_category == in.active_category);
    assert(out.stabilizer_level == in.stabilizer_level);
    assert(out.transparent_active == in.transparent_active);
    assert(out.dock_layer_width == in.dock_layer_width);
    assert(out.dock_tool_width == in.dock_tool_width);
    assert(out.dock_color_width == in.dock_color_width);
    assert(out.dock_scratchpad_width == in.dock_scratchpad_width);
    assert(out.primary_color_rgba == in.primary_color_rgba);
    assert(out.secondary_color_rgba == in.secondary_color_rgba);
    assert(out.active_preset_id == in.active_preset_id);
    assert(out.qt_geometry == in.qt_geometry);
    assert(out.qt_window_state == in.qt_window_state);

    {
        std::fstream corrupt(layout_path, std::ios::in | std::ios::out | std::ios::binary);
        assert(corrupt.is_open());
        corrupt.seekp(20, std::ios::beg);
        char b = 0;
        corrupt.read(&b, 1);
        b ^= 0x55;
        corrupt.seekp(20, std::ios::beg);
        corrupt.write(&b, 1);
    }
    LayoutSnapshot bad_out;
    assert(!LayoutStateIO::Load(layout_path, bad_out));
}

void TestToolPaletteAndPanelSwitchPersistence() {
    TempDirGuard tmp("panel_switch");
    const std::string dir_str = tmp.dir.string();

    {
        WorkspaceLayoutStore store;
        assert(store.Initialize(QString::fromStdString(dir_str)));

        ToolPanelWidget panel;
        panel.SetBrushStateStore(&store.BrushStore());
        panel.SelectTool(ToolId::Pen);

        BrushParams pen = panel.CurrentParams();
        pen.size = 37.0;
        pen.hardness = 0.45;
        panel.SetBrushParams(pen);

        panel.SelectTool(ToolId::Eraser);
        BrushParams eraser = panel.CurrentParams();
        eraser.size = 95.0;
        eraser.density = 0.60;
        panel.SetBrushParams(eraser);

        // Volta para a Caneta: deve manter 37.0 e dureza 0.45 intactos
        panel.SelectTool(ToolId::Pen);
        AssertNear(panel.CurrentParams().size, 37.0);
        AssertNear(panel.CurrentParams().hardness, 0.45);

        // Alterna para Borracha via ToggleEraser: deve manter 95.0 e densidade 0.60
        panel.ToggleEraser();
        assert(panel.CurrentToolId() == ToolId::Eraser);
        AssertNear(panel.CurrentParams().size, 95.0);
        AssertNear(panel.CurrentParams().density, 0.60);

        store.FlushAll();
    }

    // Nova sessão simulada a partir do disco
    WorkspaceLayoutStore reopened;
    assert(reopened.Initialize(QString::fromStdString(dir_str)));
    ToolPanelWidget fresh_panel;
    fresh_panel.SetBrushStateStore(&reopened.BrushStore());

    AssertNear(fresh_panel.CurrentParams().size, 37.0);
    AssertNear(fresh_panel.CurrentParams().hardness, 0.45);

    fresh_panel.SelectTool(ToolId::Eraser);
    AssertNear(fresh_panel.CurrentParams().size, 95.0);
    AssertNear(fresh_panel.CurrentParams().density, 0.60);
}

void TestPersistenceLatencyBenchmark() {
    TempDirGuard tmp("bench_perf");
    const std::string db_path = (tmp.dir / "draw_tools.bin").string();

    BrushStateStore store;
    assert(store.Open(db_path, kDefaultMaxBrushStateBytes));

    const uint64_t k_pen = BrushStateStore::ToolKey(static_cast<uint8_t>(ToolId::Pen));
    BrushParams p;
    p.size = 20.0;

    constexpr int kIterations = 500;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        p.size = 10.0 + (i % 100);
        assert(store.SaveState(k_pen, BrushStateStore::FromBrushParams(k_pen, p)));
    }
    const auto t1 = std::chrono::steady_clock::now();

    BrushStateRecord out{};
    for (int i = 0; i < kIterations; ++i) {
        assert(store.LoadLatest(k_pen, out));
    }
    const auto t2 = std::chrono::steady_clock::now();

    const double write_us = std::chrono::duration<double, std::micro>(t1 - t0).count() / kIterations;
    const double read_us = std::chrono::duration<double, std::micro>(t2 - t1).count() / kIterations;
    std::cout << "[BENCH] BrushStateStore 500 ops: write_avg=" << write_us
              << " us/op, read_avg=" << read_us << " us/op\n";
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestBrushStateStoreO1AndHistory();
    TestBrushStateStoreCompactionAtCap();
    TestZeroDensityRecordKeepsDefault();
    TestBrushStateStoreCrcCorruptionFallback();
    TestLayoutStateIORoundTripAndCrc();
    TestToolPaletteAndPanelSwitchPersistence();
    TestPersistenceLatencyBenchmark();

    std::cout << "[PASS] StatePersistence: all 7 checks passed.\n";
    return 0;
}
