// F55 — degradê com várias paradas: o de duas cores tem os pixels de antes (fórmula antiga copiada aqui),
// paradas do meio, troca seca, translúcido por cima da pintura (camada, transparência travada e máscara), e
// os presets no settings.bin e no pacote .drawbrushes, com arquivo corrompido e versões anteriores.
#include "../src/io/brush_pack.hpp"
#include "../src/io/gradient_io.hpp"
#include "../src/io/state_crc32.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/tools/gradient_tool.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <fstream>

using namespace Draw;

namespace {

constexpr int kWidth = 210;
constexpr int kHeight = 150;
constexpr Color32 kRed{220, 30, 40, 255};
constexpr Color32 kBlue{20, 90, 200, 255};

bool Near(Color32 a, Color32 b, int tolerance = 1) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance &&
           std::abs(a.a - b.a) <= tolerance;
}

// O laço de antes da F55, pixel a pixel.
Color32 OldGradient(Color32 dst, int x, int y, Vec2 start, Vec2 end, Color32 a, Color32 b, GradientType type,
                    bool lock_alpha) {
    const double dx = end.x - start.x;
    const double dy = end.y - start.y;
    const double len_sq = std::max(1.0, dx * dx + dy * dy);
    double t = 0;
    if (type == GradientType::Linear) {
        t = ((x - start.x) * dx + (y - start.y) * dy) / len_sq;
    } else {
        t = std::sqrt((x - start.x) * (x - start.x) + (y - start.y) * (y - start.y)) / std::sqrt(len_sq);
    }
    t = std::clamp(t, 0.0, 1.0);
    const double inv = 1.0 - t;
    const auto r = static_cast<uint8_t>(a.r * inv + b.r * t);
    const auto g = static_cast<uint8_t>(a.g * inv + b.g * t);
    const auto bl = static_cast<uint8_t>(a.b * inv + b.b * t);
    const auto al = static_cast<uint8_t>(a.a * inv + b.a * t);
    if (!lock_alpha) {
        return Color32(r, g, bl, al);
    }
    const double src = al / 255.0 * (dst.a / 255.0);
    const double rest = 1.0 - src;
    dst.r = static_cast<uint8_t>(r * src + dst.r * rest);
    dst.g = static_cast<uint8_t>(g * src + dst.g * rest);
    dst.b = static_cast<uint8_t>(bl * src + dst.b * rest);
    return dst;
}

Color32 Under(int x, int y) {
    return Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), 77, static_cast<uint8_t>((x * 3 + y) % 256));
}

void PaintUnder(Layer& layer) {
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            layer.Grid().SetPixel(x, y, Under(x, y));
        }
    }
}

void TestTwoStopsKeepOldPixels() {
    std::cout << "[1] duas cores: byte a byte o degradê de antes" << std::endl;
    const Vec2 start{31.5, 20.25};
    const Vec2 end{170, 120.75};
    for (const Color32 second : {kBlue, Color32(20, 90, 200, 0)}) {
        for (GradientType type : {GradientType::Linear, GradientType::Radial}) {
            for (bool lock : {false, true}) {
                Canvas canvas(kWidth, kHeight, 300.0);
                Layer& layer = *canvas.ActiveLayer();
                PaintUnder(layer);
                layer.SetLockTransparency(lock);
                canvas.GetSelection().SelectRect(RectI(5, 7, 200, 140));
                GradientTool::Apply(canvas, start, end, ResolveGradient(FactoryGradients().front(), kRed, second), type);
                for (int y = 0; y < kHeight; ++y) {
                    for (int x = 0; x < kWidth; ++x) {
                        const Color32 expected = canvas.GetSelection().IsSelected(x, y)
                                                     ? OldGradient(Under(x, y), x, y, start, end, kRed, second, type, lock)
                                                     : Under(x, y);
                        assert(layer.Grid().GetPixel(x, y) == expected);
                    }
                }
            }
        }
    }
}

GradientStop Stop(int position, Color32 color, uint8_t opacity = 255) {
    return {static_cast<uint16_t>(position), GradientColorSource::Fixed, color, opacity};
}

void TestManyStops() {
    std::cout << "[2] paradas do meio, pontas e troca seca" << std::endl;
    GradientPreset preset{"p", {Stop(800, kBlue), Stop(200, kRed), Stop(500, Color32(0, 200, 0))}};
    assert(SanitizeGradient(preset) && preset.stops.front().position == 200);
    const GradientRamp ramp = ResolveGradient(preset, {}, {});
    assert(SampleGradient(ramp, 0).color == kRed && SampleGradient(ramp, 0.2).color == kRed);
    assert(SampleGradient(ramp, 0.5).color == Color32(0, 200, 0));
    assert(SampleGradient(ramp, 0.8).color == kBlue && SampleGradient(ramp, 1).color == kBlue);
    assert(Near(SampleGradient(ramp, 0.65).color, Color32(10, 145, 100)));

    GradientPreset hard{"h", {Stop(0, kRed), Stop(500, kRed), Stop(500, kBlue), Stop(1000, kBlue)}};
    assert(SanitizeGradient(hard));
    const GradientRamp steps = ResolveGradient(hard, {}, {});
    assert(SampleGradient(steps, 0.5).color == kRed && SampleGradient(steps, 0.5001).color == kBlue);

    GradientPreset same_place{"s", {Stop(300, kRed), Stop(300, kBlue)}};
    assert(SampleGradient(ResolveGradient(same_place, {}, {}), 0).color == kRed);
    assert(SampleGradient(ResolveGradient(same_place, {}, {}), 1).color == kBlue);

    GradientPreset one{"u", {Stop(0, kRed)}};
    assert(!SanitizeGradient(one));
    for (GradientPreset factory : FactoryGradients()) {
        const GradientPreset before = factory;
        assert(SanitizeGradient(factory) && factory == before);
    }
}

void TestTranslucentGoesOver() {
    std::cout << "[3] translúcido entra por cima; a ponta transparente não mexe em nada" << std::endl;
    const GradientPreset to_nothing = FactoryGradients()[1];
    const GradientRamp ramp = ResolveGradient(to_nothing, kRed, kBlue);
    {
        Canvas canvas(kWidth, kHeight, 300.0);
        Layer& layer = *canvas.ActiveLayer();
        PaintUnder(layer);
        GradientTool::Apply(canvas, {50, 0}, {150, 0}, ramp);
        assert(layer.Grid().GetPixel(10, 40) == kRed);
        assert(layer.Grid().GetPixel(180, 40) == Under(180, 40));
        // Meio do caminho sobre pintura opaca: metade de cada.
        layer.Grid().SetPixel(100, 0, kBlue);
        GradientTool::Apply(canvas, {50, 0}, {150, 0}, ramp);
        assert(Near(layer.Grid().GetPixel(100, 0), Color32(120, 60, 120, 255)));
    }
    {
        const int wide = 3 * Tile::SIZE;
        Canvas canvas(wide, kHeight, 300.0);   // camada vazia: a cor inteira, só com menos alfa
        Layer& layer = *canvas.ActiveLayer();
        std::unordered_map<uint64_t, TilePtr> old_tiles;
        GradientTool::Apply(canvas, {0, 0}, {100, 0}, ramp, GradientType::Linear, &old_tiles);
        assert(Near(layer.Grid().GetPixel(50, 5), Color32(kRed.r, kRed.g, kRed.b, 128)));
        assert(!layer.Grid().GetTile((wide - 1) / Tile::SIZE, 0));   // sem ladrilho vazio na ponta
        assert(!old_tiles.empty());
    }
    {
        Canvas canvas(kWidth, kHeight, 300.0);
        Layer& layer = *canvas.ActiveLayer();
        PaintUnder(layer);
        layer.SetLockTransparency(true);
        GradientTool::Apply(canvas, {50, 0}, {150, 0}, ramp);
        for (int x = 0; x < kWidth; ++x) {
            assert(layer.Grid().GetPixel(x, 9).a == Under(x, 9).a);
        }
        assert(layer.Grid().GetPixel(180, 9) == Under(180, 9));
    }
    {
        Canvas canvas(kWidth, kHeight, 300.0);
        Layer& layer = *canvas.ActiveLayer();
        PaintUnder(layer);
        layer.EnableMask();
        layer.SetMaskPaintTarget(true);
        GradientTool::Apply(canvas, {50, 0}, {150, 0}, ResolveGradient(to_nothing, Color32::Black(), kBlue));
        assert(layer.MaskGrid().GetPixel(10, 9).a == 255);   // preto esconde
        assert(std::abs(layer.MaskGrid().GetPixel(100, 9).a - 128) <= 1);
        assert(layer.MaskGrid().GetPixel(180, 9).a == 0);
        assert(layer.Grid().GetPixel(100, 9) == Under(100, 9));
    }
}

GradientLibrary SampleLibrary() {
    GradientLibrary library;
    library.presets = {{"Pele ação", {Stop(0, kRed), Stop(333, kBlue, 40), Stop(1000, kRed)}},
                       {"Segue as cores",
                        {{0, GradientColorSource::Primary, Color32::Black(), 255},
                         {700, GradientColorSource::Secondary, Color32::Black(), 10}}}};
    library.active = library.presets[1];
    library.type = GradientType::Radial;
    return library;
}

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void WriteAll(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

void TestSettingsFile() {
    std::cout << "[4] settings.bin: ida e volta, padrão sem bytes a mais, corrompido não leva o resto" << std::endl;
    const auto dir = std::filesystem::temp_directory_path() / "draw_test_gradient";
    std::filesystem::create_directories(dir);
    const std::string path = (dir / "settings.bin").string();
    UserSettings plain;
    plain.export_options.folder = "/tmp/saída";   // o anexo logo antes do dos degradês
    assert(UserSettingsIO::Save(path, plain));
    const size_t plain_bytes = ReadAll(path).size();

    UserSettings mine = plain;
    mine.gradients = SampleLibrary();
    assert(UserSettingsIO::Save(path, mine));
    std::vector<uint8_t> bytes = ReadAll(path);
    assert(bytes.size() > plain_bytes);
    UserSettings back;
    assert(UserSettingsIO::Load(path, back));
    assert(back.gradients == mine.gradients && back.export_options == mine.export_options);

    UserSettings alone;   // sem o anexo de exportação antes
    alone.gradients = SampleLibrary();
    assert(UserSettingsIO::Save(path, alone) && UserSettingsIO::Load(path, back) && back.gradients == alone.gradients);

    bytes.back() ^= 0x10;
    WriteAll(path, bytes);
    assert(UserSettingsIO::Load(path, back));
    assert(back.gradients == GradientLibrary{} && back.export_options == mine.export_options);
    std::filesystem::remove_all(dir);

    // Todos os cortes possíveis do bloco: nunca aceita, nunca lê fora.
    std::vector<uint8_t> chunk;
    GradientIO::Append(chunk, SampleLibrary());
    GradientLibrary out;
    assert(GradientIO::Read(chunk.data(), chunk.size(), out) && out == SampleLibrary());
    for (size_t size = 0; size < chunk.size(); ++size) {
        const std::vector<uint8_t> cut(chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(size));
        assert(!GradientIO::Read(cut.data(), cut.size(), out));
    }

    // Bloco gravado antes de o formato existir: igual, sem o último byte. Vale linear.
    std::vector<uint8_t> earlier(chunk.begin(), chunk.end() - 1);
    constexpr size_t kSizeAt = 12;
    constexpr size_t kCrcAt = 16;
    constexpr size_t kContentAt = 20;
    const auto content_bytes = static_cast<uint32_t>(earlier.size() - kContentAt);
    const uint32_t crc = ~UpdateCrc32(earlier.data() + kContentAt, content_bytes);
    for (size_t i = 0; i < 4; ++i) {
        earlier[kSizeAt + i] = static_cast<uint8_t>(content_bytes >> (8 * i));
        earlier[kCrcAt + i] = static_cast<uint8_t>(crc >> (8 * i));
    }
    assert(GradientIO::Read(earlier.data(), earlier.size(), out));
    assert(out.type == GradientType::Linear && out.presets == SampleLibrary().presets);

    // Lista cheia com tudo no máximo: longe do teto do arquivo, que se passar perde TODAS as preferências.
    GradientLibrary full;
    for (size_t i = 0; i < kMaxGradientPresets; ++i) {
        GradientPreset preset{std::string(kMaxGradientNameBytes, 'n'), {}};
        for (size_t stop = 0; stop < kMaxGradientStops; ++stop) {
            preset.stops.push_back(Stop(static_cast<int>(stop), kRed));
        }
        full.presets.push_back(preset);
    }
    chunk.clear();
    GradientIO::Append(chunk, full);
    assert(chunk.size() < kMaxUserSettingsFileBytes / 4);
}

void TestBrushPack() {
    std::cout << "[5] pacote .drawbrushes: leva os degradês, e sem eles fica como era" << std::endl;
    std::vector<BrushPreset> brushes(1);
    brushes[0].id = "user_a";
    brushes[0].name = "Macio";
    std::vector<uint8_t> without;
    std::vector<uint8_t> with;
    assert(BrushPackBytes(brushes, without));
    assert(BrushPackBytes(brushes, with, SampleLibrary().presets));
    assert(with.size() > without.size() && std::equal(without.begin(), without.end(), with.begin()));
    BrushPackReadResult back = ParseBrushPackBytes(with.data(), with.size());
    assert(back.ok && back.presets.size() == 1 && back.gradients == SampleLibrary().presets);
    back = ParseBrushPackBytes(without.data(), without.size());
    assert(back.ok && back.gradients.empty());
    with.back() ^= 1;   // degradês estragados não derrubam os pincéis
    back = ParseBrushPackBytes(with.data(), with.size());
    assert(back.ok && back.presets.size() == 1 && back.gradients.empty());

    GradientLibrary library = SampleLibrary();
    assert(AddGradientPresets(library, SampleLibrary().presets) == 0);   // os mesmos não repetem
    assert(AddGradientPresets(library, {{"Pele ação", {Stop(0, kBlue), Stop(9, kRed)}}}) == 1);
    assert(library.presets.back().name == "Pele ação (2)");
    std::string accents = "a";
    while (accents.size() + 2 <= kMaxGradientNameBytes) {
        accents += "ã";
    }
    library.presets.push_back({accents, {Stop(0, kBlue), Stop(8, kRed)}});
    assert(AddGradientPresets(library, {{accents, {Stop(0, kBlue), Stop(7, kRed)}}}) == 1);
    const std::string& cut = library.presets.back().name;
    assert(cut.size() <= kMaxGradientNameBytes && cut.ends_with("ã (2)"));
}

} // namespace

int main(int, char**) {
    TestTwoStopsKeepOldPixels();
    TestManyStops();
    TestTranslucentGoesOver();
    TestSettingsFile();
    TestBrushPack();
    std::cout << "Gradient: todos os testes passaram." << std::endl;
    return 0;
}
