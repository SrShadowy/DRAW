#include "canvas_pixel_hash.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/io/atomic_file.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/sai1_reader.hpp"
#include "../src/io/sai2_reader.hpp"
#include "../src/io/sai2_writer.hpp"
#include "../src/io/sai2_header.hpp"
#include "../src/io/sai2_dpcm_codec.hpp"
#include "../src/io/chunk_tags.hpp"
#include "../src/ui/workspace/workspace_layout_store.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

struct TestChunk {
    uint32_t fourcc = 0;
    uint32_t layer_id = 0;
    std::vector<uint8_t> body;
};

template <typename T>
void AppendBytes(std::vector<uint8_t>& out, const T& value) {
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

void WriteSai2TestFile(const std::string& path, int32_t width, int32_t height,
                       uint32_t active_layer_id, const std::vector<TestChunk>& chunks) {
    Sai2FileHeader header{};
    std::memcpy(header.magic, "SAI-CANVAS-TYPE0", 16);
    header.width = static_cast<uint32_t>(width);
    header.height = static_cast<uint32_t>(height);
    header.chunk_count = static_cast<uint32_t>(chunks.size());
    header.active_layer_id = active_layer_id;
    header.bg_color = 0xFF808080u;
    header.bg_mode = FourCC::NORM;

    uint64_t offset = sizeof(Sai2FileHeader) + chunks.size() * sizeof(Sai2IndexEntry);
    std::vector<Sai2IndexEntry> index;
    for (const TestChunk& chunk : chunks) {
        index.push_back({chunk.fourcc, chunk.layer_id, offset});
        offset += chunk.body.size();
    }

    std::ofstream file(path, std::ios::binary);
    assert(file.is_open());
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));
    file.write(reinterpret_cast<const char*>(index.data()),
               static_cast<std::streamsize>(index.size() * sizeof(Sai2IndexEntry)));
    for (const TestChunk& chunk : chunks) {
        file.write(reinterpret_cast<const char*>(chunk.body.data()),
                   static_cast<std::streamsize>(chunk.body.size()));
    }
}

struct TestTiffHeader {
    uint16_t byte_order = 0;
    uint16_t magic = 0;
    uint32_t ifd_offset = 0;
};

struct TestTiffEntry {
    uint16_t tag = 0;
    uint16_t type = 0;
    uint32_t count = 0;
    uint32_t value_offset = 0;
};

void WriteSai1TestFile(const std::string& path, uint32_t width, uint32_t height) {
    constexpr uint32_t kIfdOffset = sizeof(TestTiffHeader);
    constexpr uint16_t kEntryCount = 3;
    constexpr uint16_t kTagWidth = 256;
    constexpr uint16_t kTagHeight = 257;
    constexpr uint32_t kUnused = 0;
    constexpr uint32_t kEntriesOffset = kIfdOffset + sizeof(uint16_t);
    constexpr uint32_t kSoftwareOffset =
        kEntriesOffset + kEntryCount * static_cast<uint32_t>(sizeof(TestTiffEntry));
    constexpr char kSoftware[] = "PaintTool SAI 1.0";

    std::vector<uint8_t> bytes(kSoftwareOffset + 18, 0);
    TestTiffHeader header{Sai1Tags::MAGIC_LITTLE_ENDIAN, Sai1Tags::TIFF_VERSION, kIfdOffset};
    std::memcpy(bytes.data(), &header, sizeof(header));
    std::memcpy(bytes.data() + kIfdOffset, &kEntryCount, sizeof(kEntryCount));
    const TestTiffEntry entries[] = {
        {kTagWidth, kUnused, kUnused, width},
        {kTagHeight, kUnused, kUnused, height},
        {Sai1Tags::TAG_SOFTWARE, kUnused, kUnused, kSoftwareOffset},
    };
    std::memcpy(bytes.data() + kEntriesOffset, entries, sizeof(entries));
    std::memcpy(bytes.data() + kSoftwareOffset, kSoftware, sizeof(kSoftware) - 1);

    std::ofstream file(path, std::ios::binary);
    assert(file.is_open());
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<uint8_t> TestLayerBody(int32_t tile_w, int32_t tile_h) {
    Sai2LayerHeader lh{};
    lh.fourcc = FourCC::LAYR;
    lh.layer_id = 2;
    lh.layer_type = FourCC::NORM;
    lh.tile_w = tile_w;
    lh.tile_h = tile_h;
    lh.blend_mode = FourCC::NORM;
    lh.opacity = 100;
    lh.flags = Sai2Codec::kSaiVisibleFlagHigh;
    std::vector<uint8_t> body(sizeof(lh) + 4, 0);
    std::memcpy(body.data(), &lh, sizeof(lh));
    return body;
}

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
            Color32 expected = src.GetLayer(1)->Grid().GetPixel(x, y);
            const int shown = 255 - src.GetLayer(1)->MaskGrid().GetPixel(x, y).a;   // a máscara sai aplicada
            expected.a = static_cast<uint8_t>(expected.a * shown / 255);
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

// F25: o .sai2 não tem a máscara separada, então ela sai aplicada: o que se vê é o que se grava.
void TestSai2KeepsTheLookOfMasks(const std::string& dir_path) {
    std::cout << "[Teste 2b] .sai2: mascara da camada e da pasta saem aplicadas; a desativada, nao..." << std::endl;
    constexpr int kSide = 300;
    Canvas src(kSide, kSide, 300.0);
    src.ClearLayers();
    const LayerPtr folder = src.AddFolder("Pasta");
    const LayerPtr inside = src.AddLayer("Dentro");
    inside->SetParentFolderId(folder->Id());
    const LayerPtr outside = src.AddLayer("Fora");
    const LayerPtr switched_off = src.AddLayer("Desativada");
    for (const LayerPtr& layer : {inside, outside, switched_off}) {
        for (int y = 0; y < kSide; ++y) {
            for (int x = 0; x < kSide; ++x) {
                layer->Grid().SetPixel(x, y, Color32(200, 90, 30, 240));
            }
        }
    }
    const auto hide = [](const LayerPtr& layer, int x0, int x1, uint8_t amount) {
        layer->EnableMask(true);
        for (int y = 0; y < kSide; ++y) {
            for (int x = x0; x < x1; ++x) {
                layer->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, amount));
            }
        }
    };
    hide(folder, 0, 40, 255);
    hide(inside, 30, 70, 100);
    hide(outside, 250, 280, 255);   // atravessa a borda do ladrilho de 256
    hide(switched_off, 0, kSide, 255);
    switched_off->SetMaskActive(false);
    const uint64_t before = TestHash::HashCanvasPixels(src);

    const Sai2CompatibilityReport report = Sai2Writer::CheckCompatibility(src);
    const auto warns = [&report](const std::string& text) {
        return std::count_if(report.warnings.begin(), report.warnings.end(),
                             [&text](const std::string& w) { return w.find(text) != std::string::npos; });
    };
    assert(warns("sai aplicada") == 3 && warns("desativada") == 1);

    const std::string path = dir_path + "/masks.sai2";
    assert(IsOk(Sai2Writer::SaveToFile(path, src)));
    assert(TestHash::HashCanvasPixels(src) == before);   // gravar não mexe no desenho aberto
    assert(inside->HasMask() && folder->HasMask());

    Canvas back(16, 16, 72.0);
    Sai2Reader reader;
    assert(IsOk(reader.LoadFromFile(path, back)));
    const auto alpha = [&](const LayerPtr& layer, int x) {
        return static_cast<int>(back.GetLayer(static_cast<size_t>(src.FindLayerIndexById(layer->Id())))->Grid().GetPixel(x, 123).a);
    };
    constexpr int kHalfHidden = 240 * (255 - 100) / 255;
    assert(alpha(inside, 10) == 0 && alpha(inside, 35) == 0);   // a pasta esconde, também por cima da dela
    assert(alpha(inside, 50) == kHalfHidden && alpha(inside, 70) == 240);
    assert(alpha(outside, 10) == 240 && alpha(outside, 249) == 240);
    assert(alpha(outside, 250) == 0 && alpha(outside, 260) == 0 && alpha(outside, 280) == 240);
    assert(alpha(switched_off, 150) == 240);
}

void TestSai2RejectsHugeCountsAndSkipsFpixTiles(const std::string& dir_path) {
    std::cout << "[Teste 4] Testando limites de contagem e ladrilhos FPIX invalidos no Sai2Reader..." << std::endl;
    constexpr int32_t kCanvasSide = 32;
    constexpr uint32_t kLayerId = 2;
    constexpr int32_t kHugeTileHeight = 2000000000;
    constexpr uint32_t kHugeRowSize = 4000000000u;
    constexpr uint32_t kFpixTileCount = 4;
    constexpr uint32_t kFpixCompSizeOne = 1;
    Sai2Reader reader;

    {
        const std::string path = dir_path + "/huge_height.sai2";
        std::vector<uint8_t> lpix;
        AppendBytes(lpix, FourCC::DPCM);
        WriteSai2TestFile(path, kCanvasSide, kCanvasSide, kLayerId,
                          {{FourCC::LAYR, kLayerId, TestLayerBody(1, kHugeTileHeight)},
                           {FourCC::LPIX, kLayerId, lpix}});
        Canvas canvas(1, 1);
        assert(IsOk(reader.LoadFromFile(path, canvas)));
    }

    {
        const std::string path = dir_path + "/huge_row.sai2";
        std::vector<uint8_t> lpix;
        AppendBytes(lpix, FourCC::DPCM);
        AppendBytes(lpix, kHugeRowSize);
        WriteSai2TestFile(path, kCanvasSide, kCanvasSide, kLayerId,
                          {{FourCC::LAYR, kLayerId, TestLayerBody(1, 1)},
                           {FourCC::LPIX, kLayerId, lpix}});
        Canvas canvas(1, 1);
        assert(IsOk(reader.LoadFromFile(path, canvas)));
    }

    {
        const std::string path = dir_path + "/fpix_skip.sai2";
        std::vector<uint8_t> fpix;
        AppendBytes(fpix, kFpixTileCount);
        for (uint32_t i = 0; i < kFpixTileCount; ++i) {
            AppendBytes(fpix, static_cast<int32_t>(i));
            AppendBytes(fpix, static_cast<int32_t>(i));
            AppendBytes(fpix, kFpixCompSizeOne);
            fpix.push_back(0);
        }
        WriteSai2TestFile(path, kCanvasSide, kCanvasSide, kLayerId,
                          {{FourCC::LAYR, kLayerId, TestLayerBody(1, 1)},
                           {FourCC::FPIX, kLayerId, fpix}});
        Canvas canvas(1, 1);
        assert(IsOk(reader.LoadFromFile(path, canvas)));
        assert(canvas.LayerCount() == 1);
        const Layer* layer = canvas.GetLayer(0);
        assert(layer != nullptr);
        assert(layer->Grid().ActiveTileCount() == 0);
    }
}

void TestSai1RejectsInvalidDimensions(const std::string& dir_path) {
    std::cout << "[Teste 5] Testando dimensoes invalidas no Sai1Reader..." << std::endl;
    constexpr uint32_t kValidHeight = 32;
    constexpr uint32_t kHugeWidth = 4000000000u;
    Sai1Reader reader;

    {
        const std::string path = dir_path + "/sai1_zero_width.sai";
        WriteSai1TestFile(path, 0, kValidHeight);
        Canvas canvas(1, 1);
        assert(reader.LoadFromFile(path, canvas) == Status::CorruptedData);
    }

    {
        const std::string path = dir_path + "/sai1_huge_width.sai";
        WriteSai1TestFile(path, kHugeWidth, kValidHeight);
        Canvas canvas(1, 1);
        assert(reader.LoadFromFile(path, canvas) == Status::CorruptedData);
    }
}

void TestAtomicFileAndLayoutStore(const QString& dir_path) {
    std::cout << "[Teste 3] Testando AtomicFileWriter e WorkspaceLayoutStore..." << std::endl;
    const std::string target = dir_path.toStdString() + "/atomic_sample.bin";
    {
        AtomicFileWriter writer(target);
        assert(writer.IsOpen());
        assert(writer.TempPath() != target + ".tmp");
        writer.Stream() << "VERSION_1";
        assert(IsOk(writer.Commit()));
    }
    {
        AtomicFileWriter first(target + ".unique");
        AtomicFileWriter second(target + ".unique");
        assert(first.IsOpen() && second.IsOpen());
        assert(first.TempPath() != second.TempPath());
        assert(first.TempPath() != target + ".unique.tmp");
        first.Abort();
        second.Abort();
    }
    {
        const std::string cleanup_dir = dir_path.toStdString() + "/atomic_cleanup";
        std::filesystem::create_directories(cleanup_dir);
        const std::string target_cleanup = cleanup_dir + "/desenho.draw";
        const std::string stale = cleanup_dir + "/desenho.draw.0123456789abcdef.tmp";
        const std::string fresh = cleanup_dir + "/desenho.draw.1111111111111111.tmp";
        const std::string other = cleanup_dir + "/outro.draw.0123456789abcdef.tmp";
        const std::string annotated = cleanup_dir + "/desenho.draw.anotacoes.tmp";
        for (const std::string& path : {stale, fresh, other, annotated}) {
            std::ofstream f(path, std::ios::binary);
            f << "x";
        }
        const auto old_time =
            std::filesystem::file_time_type::clock::now() - std::chrono::hours(48);
        std::filesystem::last_write_time(stale, old_time);
        std::filesystem::last_write_time(other, old_time);
        std::filesystem::last_write_time(annotated, old_time);
        {
            AtomicFileWriter writer(target_cleanup);
            assert(writer.IsOpen());
            assert(!std::filesystem::exists(stale));
            assert(std::filesystem::exists(fresh));
            assert(std::filesystem::exists(other));
            assert(std::filesystem::exists(annotated));
            writer.Abort();
        }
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
    {
        // Destino que não se deixa substituir (aqui uma pasta com conteúdo; no Windows, um arquivo
        // aberto por outro programa): nunca responder que salvou.
        const std::string blocked = dir_path.toStdString() + "/ocupado.draw";
        std::filesystem::create_directories(blocked + "/dentro");
        AtomicFileWriter writer(blocked);
        assert(writer.IsOpen());
        writer.Stream() << "NOVO";
        assert(!IsOk(writer.Commit()));
        assert(!std::filesystem::exists(writer.TempPath()));
        assert(std::filesystem::exists(blocked + "/dentro"));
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
    TestSai2KeepsTheLookOfMasks(temp_dir.path().toStdString());
    TestAtomicFileAndLayoutStore(temp_dir.path());
    TestSai2RejectsHugeCountsAndSkipsFpixTiles(temp_dir.path().toStdString());
    TestSai1RejectsInvalidDimensions(temp_dir.path().toStdString());

    std::cout << "Todos os testes de IOFormats passaram com sucesso!" << std::endl;
    return 0;
}
