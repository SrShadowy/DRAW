// Arquivos pequenos que declaram tamanhos enormes: o leitor recusa, ou abre sem gastar a memória que
// eles pedem. Os números de cada caso são os que derrubavam o programa.
#include "../src/io/file_manager.hpp"
#include "../src/io/solid_fill.hpp"
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include <zlib.h>
#if defined(__linux__)
#include <sys/resource.h>
#endif

using namespace Draw;

namespace {

using Bytes = std::vector<uint8_t>;

// Bem acima do que os casos precisam e bem abaixo do que eles pediam (0,9 a 73 GB).
constexpr long kMaxPeakGrowthMb = 400;

[[nodiscard]] long PeakMb() {
#if defined(__linux__)
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_maxrss / 1024;
#else
    return 0;   // o pico só é medido no Linux; os outros sistemas conferem o resultado
#endif
}

void Put16(Bytes& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v >> 8));
    b.push_back(static_cast<uint8_t>(v));
}

void Put32(Bytes& b, uint32_t v) {
    Put16(b, v >> 16);
    Put16(b, v & 0xFFFF);
}

void PutText(Bytes& b, const std::string& text) { b.insert(b.end(), text.begin(), text.end()); }
void PutAll(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }

struct Opened {
    Status status = Status::Success;
    Canvas canvas;
    DrawLoadReport report;
};

Opened Open(const Bytes& bytes, const char* extension) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / (std::string("draw_test_hostil") + extension);
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const long before = PeakMb();
    Opened o;
    FileManager files;
    o.status = files.OpenDocument(path.string(), o.canvas, &o.report);
    const long growth = PeakMb() - before;
    std::cout << "    " << bytes.size() << " bytes: +" << growth << " MB\n";
    assert(growth < kMaxPeakGrowthMb);
    std::filesystem::remove(path);
    return o;
}

Bytes PsdHeader(uint32_t channels, uint32_t height, uint32_t width, uint32_t color_mode) {
    Bytes b;
    PutText(b, "8BPS");
    Put16(b, 1);
    b.insert(b.end(), 6, 0);
    Put16(b, channels);
    Put32(b, height);
    Put32(b, width);
    Put16(b, 8);
    Put16(b, color_mode);
    Put32(b, 0);   // paleta
    Put32(b, 0);   // recursos
    return b;
}

constexpr uint32_t kGray = 1;
constexpr uint32_t kRgb = 3;
constexpr uint32_t kRle = 1;
constexpr uint32_t kZip = 2;

struct Rect {
    int32_t top = 0;
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
};

struct Channel {
    int16_t id = 0;
    uint32_t bytes = 0;
};

Bytes LayerRecord(const Rect& r, const std::vector<Channel>& channels, bool hidden_outside) {
    Bytes b;
    for (const int32_t side : {r.top, r.left, r.bottom, r.right}) {
        Put32(b, static_cast<uint32_t>(side));
    }
    Put16(b, static_cast<uint32_t>(channels.size()));
    for (const Channel& c : channels) {
        Put16(b, static_cast<uint16_t>(c.id));
        Put32(b, c.bytes);
    }
    PutText(b, "8BIMnorm");
    PutAll(b, {255, 0, 0, 0});
    Bytes extra;
    if (hidden_outside) {
        Put32(extra, 20);
        extra.insert(extra.end(), 20, 0);   // máscara vazia, e fora dela tudo escondido
    } else {
        Put32(extra, 0);
    }
    Put32(extra, 0);
    Put32(extra, 0);   // nome vazio, com o enchimento
    Put32(b, static_cast<uint32_t>(extra.size()));
    PutAll(b, extra);
    return b;
}

void PutLayers(Bytes& psd, const std::vector<Bytes>& records, const Bytes& data) {
    Bytes info;
    Put16(info, static_cast<uint32_t>(records.size()));
    for (const Bytes& record : records) {
        PutAll(info, record);
    }
    PutAll(info, data);
    Put32(psd, static_cast<uint32_t>(info.size() + 8));
    Put32(psd, static_cast<uint32_t>(info.size()));
    PutAll(psd, info);
    Put32(psd, 0);
}

[[nodiscard]] size_t DistinctTiles(const SparseGrid& grid) {
    std::unordered_set<const Tile*> seen;
    for (const auto& [key, tile] : grid.Tiles()) {
        seen.insert(tile.get());
    }
    return seen.size();
}

void TestPsdHeader() {
    std::cout << "[1] PSD de 40 bytes: canais, lados e tabela de linhas que o arquivo não contém\n";
    const auto merged_rle = [](uint32_t channels, uint32_t height, uint32_t width) {
        Bytes b = PsdHeader(channels, height, width, kGray);
        Put32(b, 0);   // sem camadas
        Put16(b, kRle);
        assert(b.size() == 40);
        return Open(b, ".psd").status;
    };
    assert(!IsOk(merged_rle(65535, 100000, 1)));
    assert(!IsOk(merged_rle(57, 100, 100)));
    assert(!IsOk(merged_rle(0, 100, 100)));
    assert(!IsOk(merged_rle(1, 30001, 1)) && !IsOk(merged_rle(1, 1, 30001)));
    assert(!IsOk(merged_rle(56, 30000, 30000)));
}

void TestPsdLayerRows() {
    std::cout << "[2] PSD: camada com 1,8 bilhão de linhas, e cantos que estouram 32 bits\n";
    const int32_t far = 2147483647;
    for (const Rect& rect : {Rect{0, 0, 1799999999, 1}, Rect{-far, -far, far, far}, Rect{far, far, -far, -far}}) {
        Bytes b = PsdHeader(1, 100, 100, kGray);
        Bytes data;
        Put16(data, kRle);
        PutLayers(b, {LayerRecord(rect, {{0, 2}}, false)}, data);
        const Opened o = Open(b, ".psd");
        assert(IsOk(o.status) && o.canvas.GetLayer(0)->Grid().ActiveTileCount() == 0);
    }
}

void TestPsdUnusedChannels() {
    std::cout << "[3] PSD: canais que o DRAW não usa não são descomprimidos\n";
    constexpr uint32_t kSide = 4000;
    constexpr int kChannels = 60;
    constexpr uint8_t kValue = 77;
    const Bytes raw(size_t{kSide} * kSide, kValue);
    uLongf packed_size = compressBound(static_cast<uLong>(raw.size()));
    Bytes packed(packed_size);
    [[maybe_unused]] const int zipped =
        compress2(packed.data(), &packed_size, raw.data(), static_cast<uLong>(raw.size()), Z_BEST_COMPRESSION);
    assert(zipped == Z_OK);
    packed.resize(packed_size);

    std::vector<Channel> channels;
    Bytes data;
    for (int i = 0; i < kChannels; ++i) {
        channels.push_back({static_cast<int16_t>(i), static_cast<uint32_t>(packed.size() + 2)});
        Put16(data, kZip);
        PutAll(data, packed);
    }
    Bytes b = PsdHeader(3, kSide, kSide, kRgb);
    PutLayers(b, {LayerRecord({0, 0, kSide, kSide}, channels, false)}, data);
    const Opened o = Open(b, ".psd");
    assert(IsOk(o.status) && o.report.damaged_items.empty());
    assert(o.canvas.GetLayer(0)->Grid().GetPixel(kSide - 1, kSide - 1) == Color32(kValue, kValue, kValue, 255));
}

void TestHiddenMasks() {
    std::cout << "[4] PSD: máscaras que escondem a folha toda dividem os ladrilhos\n";
    constexpr int32_t kSide = 30000;
    constexpr size_t kLayers = 20;
    Bytes b = PsdHeader(1, kSide, kSide, kGray);
    PutLayers(b, std::vector<Bytes>(kLayers, LayerRecord({}, {}, true)), {});
    const Opened o = Open(b, ".psd");
    assert(IsOk(o.status) && o.canvas.LayerCount() == kLayers && o.report.damaged_items.empty());
    for (size_t i = 0; i < kLayers; ++i) {
        const Layer& layer = *o.canvas.GetLayer(i);
        assert(layer.HasMask() && DistinctTiles(layer.MaskGrid()) <= 4);
        assert(layer.MaskGrid().GetPixel(0, 0).a == 255 && layer.MaskGrid().GetPixel(kSide - 1, kSide - 1).a == 255);
        assert(layer.MaskGrid().GetPixel(kSide, 0).a == 0 && layer.MaskGrid().GetPixel(0, kSide).a == 0);
    }
}

void TestSharedFill() {
    std::cout << "[5] a folha de uma cor: mesmos pixels de antes, e escrever num ladrilho não muda os outros\n";
    const Color32 color(10, 20, 30, 200);
    for (const auto& [w, h] : {std::pair{1, 1}, {256, 256}, {257, 255}, {700, 520}, {512, 768}}) {
        SparseGrid grid;
        FillSolidShared(grid, w, h, color);
        for (int32_t y = -1; y <= h; ++y) {
            for (int32_t x = -1; x <= w; ++x) {
                const bool inside = x >= 0 && y >= 0 && x < w && y < h;
                assert(grid.GetPixel(x, y) == (inside ? color : Color32::Transparent()));
            }
        }
    }
    SparseGrid grid;
    FillSolidShared(grid, 1024, 1024, color);
    assert(grid.ActiveTileCount() == 16 && DistinctTiles(grid) == 4);
    const Color32 other(1, 2, 3, 255);
    grid.SetPixel(300, 300, other);
    assert(grid.GetPixel(300, 300) == other && grid.GetPixel(300 + Tile::SIZE, 300) == color);
    assert(grid.GetPixel(300 - Tile::SIZE, 300) == color);
    SparseGrid none;
    FillSolidShared(none, 1024, 1024, Color32(9, 9, 9, 0));
    assert(none.ActiveTileCount() == 0);
}

void TestImageHeaders() {
    std::cout << "[6] BMP e PPM só com o cabeçalho; inteiros seguem abrindo\n";
    const auto bmp = [](uint32_t side) {
        Bytes b(54, 0);
        const auto put = [&b](size_t at, uint32_t v) {
            for (size_t i = 0; i < 4; ++i) {
                b[at + i] = static_cast<uint8_t>(v >> (8 * i));
            }
        };
        b[0] = 'B';
        b[1] = 'M';
        put(10, 54);
        put(14, 40);
        put(18, side);
        put(22, side);
        b[26] = 1;
        b[28] = 32;
        return b;
    };
    assert(!IsOk(Open(bmp(32768), ".bmp").status));
    Bytes small = bmp(2);
    small.insert(small.end(), 16, 255);
    assert(IsOk(Open(small, ".bmp").status));
    small.pop_back();
    assert(!IsOk(Open(small, ".bmp").status));

    const auto ppm = [](const std::string& header, size_t pixel_bytes) {
        Bytes b;
        PutText(b, header);
        b.insert(b.end(), pixel_bytes, 255);
        return Open(b, ".ppm").status;
    };
    assert(!IsOk(ppm("P6 32768 32768 255\n", 0)));
    assert(IsOk(ppm("P6 2 2 255\n", 12)) && !IsOk(ppm("P6 2 2 255\n", 11)));
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestPsdHeader();
    TestPsdLayerRows();
    TestPsdUnusedChannels();
    TestHiddenMasks();
    TestSharedFill();
    TestImageHeaders();
    std::cout << "HostileFiles OK\n";
    return 0;
}
