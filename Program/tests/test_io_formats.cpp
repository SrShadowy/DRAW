#include "../src/core/canvas/canvas.hpp"
#include "../src/io/atomic_file.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/sai2_reader.hpp"
#include "../src/io/sai2_writer.hpp"
#include "../src/ui/workspace/workspace_layout_store.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace Draw;

namespace {

Canvas BuildMultiLayerTestCanvas() {
    Canvas canvas(320, 300, 300.0);
    canvas.SetPaperColor(Color32(248, 244, 240, 255));
    canvas.ClearLayers();

    LayerPtr folder = canvas.AddFolder("Pasta Principal");
    folder->SetOpacity(0.85f);
    folder->SetVisible(true);

    LayerPtr child = canvas.AddLayer("Pintura Base", LayerType::Raster);
    child->SetParentFolderId(folder->Id());
    child->SetBlendMode(BlendMode::Multiply);
    child->SetOpacity(0.75f);
    child->SetColorTag(3);
    child->SetLayerColorEnabled(true);
    child->SetLayerColor(Color32(30, 120, 220, 255));
    child->SetSubColor(Color32(250, 250, 255, 255));

    for (int y = 0; y < 300; ++y) {
        for (int x = 0; x < 320; ++x) {
            if ((x + y) % 3 == 0 || (x >= 200 && y >= 200)) {
                const uint8_t r = static_cast<uint8_t>((x * 7) % 256);
                const uint8_t g = static_cast<uint8_t>((y * 5) % 256);
                const uint8_t b = static_cast<uint8_t>(((x ^ y) * 3) % 256);
                const uint8_t a = (y < 150) ? 255 : static_cast<uint8_t>(64 + (x % 192));
                child->Grid().SetPixel(x, y, Color32(r, g, b, a));
            }
        }
    }

    child->EnableMask(true);
    for (int y = 40; y < 120; ++y) {
        for (int x = 40; x < 120; ++x) {
            child->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, 180));
        }
    }

    LayerPtr linework = canvas.AddLayer("Lineart", LayerType::Raster);
    linework->SetClippingGroup(true);
    linework->Grid().SetPixel(50, 50, Color32(10, 20, 30, 255));
    linework->Grid().SetPixel(270, 270, Color32(200, 40, 80, 200));

    return canvas;
}

void TestDrawRoundTrip(const std::string& dir_path) {
    std::cout << "[Teste 1] Testando DrawIO Save/Load completo..." << std::endl;
    Canvas src = BuildMultiLayerTestCanvas();
    const std::string draw_path = dir_path + "/roundtrip.draw";
    assert(IsOk(DrawIO::Save(draw_path, src)));

    Canvas dst(16, 16, 72.0);
    assert(IsOk(DrawIO::Load(draw_path, dst)));
    assert(dst.Width() == src.Width());
    assert(dst.Height() == src.Height());
    assert(dst.LayerCount() == src.LayerCount());
    assert(dst.PaperColor() == src.PaperColor());

    const Layer* dst_folder = dst.GetLayer(0);
    const Layer* dst_child = dst.GetLayer(1);
    const Layer* dst_line = dst.GetLayer(2);
    assert(dst_folder && dst_folder->Type() == LayerType::Folder);
    assert(dst_child && dst_child->ParentFolderId() == dst_folder->Id());
    assert(dst_child->Mode() == BlendMode::Multiply);
    assert(dst_child->HasLayerColor());
    assert(dst_child->LayerColor() == Color32(30, 120, 220, 255));
    assert(dst_child->HasMask());
    assert(dst_child->MaskGrid().GetPixel(60, 60).a == 180);
    assert(dst_child->Grid().GetPixel(240, 240) == src.GetLayer(1)->Grid().GetPixel(240, 240));
    assert(dst_line && dst_line->IsClippingGroup());
    assert(dst_line->Grid().GetPixel(270, 270) == Color32(200, 40, 80, 200));

    const std::string corrupt_path = dir_path + "/corrupt.draw";
    {
        std::ofstream f(corrupt_path, std::ios::binary);
        f << "NOT_A_DRAW_FILE";
    }
    Canvas bad(10, 10);
    assert(!IsOk(DrawIO::Load(corrupt_path, bad)));
    assert(!IsOk(DrawIO::Load(dir_path + "/missing.draw", bad)));
}

void TestSai2RoundTrip(const std::string& dir_path) {
    std::cout << "[Teste 2] Testando Sai2Writer/Sai2Reader round-trip e compatibilidade..." << std::endl;
    Canvas src = BuildMultiLayerTestCanvas();
    const Sai2CompatibilityReport report = Sai2Writer::CheckCompatibility(src);
    assert(report.is_fully_representable == report.warnings.empty());

    const std::string sai_path = dir_path + "/roundtrip.sai2";
    assert(IsOk(Sai2Writer::SaveToFile(sai_path, src)));

    Canvas dst(16, 16, 72.0);
    Sai2Reader reader;
    assert(IsOk(reader.LoadFromFile(sai_path, dst)));
    assert(dst.Width() == src.Width());
    assert(dst.Height() == src.Height());
    assert(dst.LayerCount() == src.LayerCount());

    for (int y = 0; y < 300; y += 7) {
        for (int x = 0; x < 320; x += 7) {
            const Color32 expected = src.GetLayer(1)->Grid().GetPixel(x, y);
            const Color32 actual = dst.GetLayer(1)->Grid().GetPixel(x, y);
            assert(expected == actual);
        }
    }

    const std::string corrupt_sai = dir_path + "/corrupt.sai2";
    {
        std::ofstream f(corrupt_sai, std::ios::binary);
        f << "SAI2_CORRUPT_HEADER";
    }
    Canvas bad(10, 10);
    assert(!IsOk(reader.LoadFromFile(corrupt_sai, bad)));
}

void TestAtomicFileAndLayoutStore(const QString& dir_path) {
    std::cout << "[Teste 3] Testando AtomicFileWriter e WorkspaceLayoutStore..." << std::endl;
    const std::string target = dir_path.toStdString() + "/atomic_sample.bin";
    {
        AtomicFileWriter writer(target);
        assert(writer.IsOpen());
        writer.Stream() << "VERSION_1";
        assert(IsOk(writer.Commit()));
    }
    {
        AtomicFileWriter aborted(target);
        assert(aborted.IsOpen());
        aborted.Stream() << "PARTIAL_DATA";
        aborted.Abort();
        assert(!std::filesystem::exists(aborted.TempPath()));
    }
    {
        AtomicFileWriter writer2(target);
        assert(writer2.IsOpen());
        writer2.Stream() << "VERSION_2";
        assert(IsOk(writer2.Commit()));
        assert(std::filesystem::exists(target + ".bak"));
    }

    WorkspaceLayoutStore store;
    assert(store.Initialize(dir_path));

    LayoutSnapshot snap;
    snap.win_w = 1600;
    snap.win_h = 960;
    snap.dock_layer_width = 275;
    snap.dock_tool_width = 240;
    snap.active_preset_id = "ink_gpen";
    snap.qt_geometry = {1, 2, 3, 4};
    snap.qt_window_state = {5, 6, 7};
    store.SaveLayoutNow(snap);

    LayoutSnapshot loaded;
    assert(store.LoadWithLegacyFallback(loaded));
    assert(loaded.win_w == 1600);
    assert(loaded.win_h == 960);
    assert(loaded.dock_layer_width == 275);
    assert(loaded.active_preset_id == "ink_gpen");
    assert(loaded.qt_geometry == snap.qt_geometry);
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QTemporaryDir temp_dir;
    assert(temp_dir.isValid());

    TestDrawRoundTrip(temp_dir.path().toStdString());
    TestSai2RoundTrip(temp_dir.path().toStdString());
    TestAtomicFileAndLayoutStore(temp_dir.path());

    std::cout << "Todos os testes de IOFormats passaram com sucesso!" << std::endl;
    return 0;
}
