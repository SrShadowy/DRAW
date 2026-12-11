// F21i — pacote .drawbrushes (vários pincéis num fluxo zlib): ida e volta na ordem com máscaras e
// parâmetros bit a bit; menor que os .drawbrush somados; recusa cabeçalho, versão, contagem, tamanho
// declarado acima do teto e fluxo truncado; pula uma entrada ruim e abre as outras.
#include "../src/io/brush_pack.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/brush/brush_param_catalog.hpp"
#include "../src/brush/brush_tip.hpp"

#include <zlib.h>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTipSide = 128;
constexpr std::size_t kHeaderBytes = sizeof(kBrushPackMagic) + 3 * sizeof(uint32_t);
constexpr std::size_t kVersionOffset = sizeof(kBrushPackMagic);
constexpr std::size_t kCountOffset = kVersionOffset + sizeof(uint32_t);
constexpr std::size_t kRawSizeOffset = kCountOffset + sizeof(uint32_t);

void PutU32(std::vector<uint8_t>& bytes, std::size_t at, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        bytes[at + i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    out.resize(out.size() + 4);
    PutU32(out, out.size() - 4, value);
}

bool SameParams(const BrushParams& a, const BrushParams& b) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if (desc.get(a) != desc.get(b)) {
            return false;
        }
    }
    return true;
}

// Ponta redonda macia (o caso comum): queda radial com um pouco de ruído determinístico.
std::shared_ptr<BrushTip> SoftRoundTip(int side, int seed) {
    std::vector<uint8_t> mask(static_cast<std::size_t>(side) * side);
    const double center = (side - 1) / 2.0;
    uint32_t state = static_cast<uint32_t>(seed) * 2654435761u + 1u;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const double r = std::hypot(x - center, y - center) / center;
            state = state * 1664525u + 1013904223u;
            const int noise = static_cast<int>((state >> 28) & 3u);
            const double v = r >= 1.0 ? 0.0 : (1.0 - r * r) * 250.0;
            mask[static_cast<std::size_t>(y) * side + x] = static_cast<uint8_t>(std::min(255.0, v + noise));
        }
    }
    return BrushTip::FromMask(side, side, std::move(mask), "macia");
}

std::vector<BrushPreset> SamplePresets() {
    std::vector<BrushPreset> presets(3);
    presets[0].id = "user_a";
    presets[0].name = "Macio";
    presets[0].params.size = 40;
    presets[0].params.custom_tip = SoftRoundTip(kTipSide, 1);
    presets[0].params.texture = SoftRoundTip(kTipSide / 2, 2);

    presets[1].id = "user_b";
    presets[1].name = "Óleo molhado";
    presets[1].params.mode = BrushPaintMode::Brush;
    presets[1].params.wet_paint = true;
    presets[1].params.wet_strokes = 13;
    presets[1].params.dry_pickup = 0.375;
    presets[1].params.custom_tip = SoftRoundTip(kTipSide, 3);
    presets[1].params.tip_frames = {presets[1].params.custom_tip, SoftRoundTip(kTipSide, 4)};

    presets[2].id = "user_c";
    presets[2].name = "Redondo sem ponta";
    presets[2].params.density = 0.6;
    return presets;
}

bool SameMask(const std::shared_ptr<BrushTip>& a, const std::shared_ptr<BrushTip>& b) {
    if (!a || !b) {
        return !a && !b;
    }
    return a->Width() == b->Width() && a->Height() == b->Height() && a->Mask() == b->Mask();
}

void TestRoundTrip() {
    std::cout << "[1] .drawbrushes: ida e volta na ordem, mascaras e parametros bit a bit\n";
    const std::vector<BrushPreset> presets = SamplePresets();
    std::vector<uint8_t> bytes;
    assert(BrushPackBytes(presets, bytes));
    const BrushPackReadResult back = ParseBrushPackBytes(bytes.data(), bytes.size());
    assert(back.ok && back.skipped_invalid == 0);
    assert(back.presets.size() == presets.size());
    for (std::size_t i = 0; i < presets.size(); ++i) {
        const BrushPreset& a = presets[i];
        const BrushPreset& b = back.presets[i];
        assert(a.id == b.id && a.name == b.name && !b.is_builtin);
        assert(SameParams(a.params, b.params));
        assert(SameMask(a.params.custom_tip, b.params.custom_tip));
        assert(SameMask(a.params.texture, b.params.texture));
        assert(a.params.tip_frames.size() == b.params.tip_frames.size());
        for (std::size_t f = 0; f < a.params.tip_frames.size(); ++f) {
            assert(SameMask(a.params.tip_frames[f], b.params.tip_frames[f]));
        }
    }
    assert(back.presets[1].params.wet_paint && back.presets[1].params.wet_strokes == 13);
    assert(!BrushPackBytes({}, bytes));
}

void TestSmallerThanSeparateFiles() {
    std::cout << "[2] o pacote ocupa menos que os .drawbrush somados\n";
    std::vector<BrushPreset> presets = SamplePresets();
    for (int i = 0; i < 6; ++i) {   // vários pincéis parecidos, como um conjunto real
        BrushPreset copy = presets[i % 2];
        copy.id += std::to_string(i);
        copy.params.size += i;
        presets.push_back(copy);
    }
    std::size_t separate = 0;
    for (const BrushPreset& preset : presets) {
        std::vector<uint8_t> one;
        assert(BrushFileBytes(preset, one));
        separate += one.size();
    }
    std::vector<uint8_t> pack;
    assert(BrushPackBytes(presets, pack));
    std::cout << "    " << presets.size() << " pincéis: separados " << separate << " bytes, pacote "
              << pack.size() << " bytes\n";
    assert(pack.size() < separate);
}

std::vector<uint8_t> PackFromRaw(const std::vector<uint8_t>& raw, uint32_t count) {
    std::vector<uint8_t> bytes(kBrushPackMagic, kBrushPackMagic + sizeof(kBrushPackMagic));
    AppendU32(bytes, kBrushPackVersion);
    AppendU32(bytes, count);
    AppendU32(bytes, static_cast<uint32_t>(raw.size()));
    uLongf len = compressBound(static_cast<uLong>(raw.size()));
    bytes.resize(kHeaderBytes + len);
    assert(compress2(bytes.data() + kHeaderBytes, &len, raw.data(), static_cast<uLong>(raw.size()), 9) == Z_OK);
    bytes.resize(kHeaderBytes + len);
    return bytes;
}

void TestRejectsCorrupt() {
    std::cout << "[3] recusa magico, versao, contagem, tamanho acima do teto e fluxo truncado\n";
    std::vector<uint8_t> good;
    assert(BrushPackBytes(SamplePresets(), good));

    auto rejects = [](std::vector<uint8_t> bytes) {
        return !ParseBrushPackBytes(bytes.data(), bytes.size()).ok;
    };
    std::vector<uint8_t> bad = good;
    bad[0] = 'X';
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kVersionOffset, kBrushPackVersion + 1);
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kCountOffset, 0);
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kCountOffset, kBrushPackMaxBrushes + 1);
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kRawSizeOffset, static_cast<uint32_t>(kBrushPackMaxRawBytes + 1));   // bomba zip
    assert(rejects(bad));
    bad = good;
    bad.resize(good.size() / 2);
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kCountOffset, 4);   // declara mais pincéis do que há no fluxo
    assert(rejects(bad));
    bad = good;
    PutU32(bad, kCountOffset, 2);   // sobra fluxo depois da contagem
    assert(rejects(bad));
    assert(!ParseBrushPackBytes(nullptr, 0).ok);
}

void TestSkipsBadEntry() {
    std::cout << "[4] entrada ruim e pulada, as outras abrem\n";
    const std::vector<BrushPreset> presets = SamplePresets();
    std::vector<uint8_t> raw;
    std::vector<uint8_t> entry;
    assert(BrushFileBytes(presets[0], entry, Z_NO_COMPRESSION));
    AppendU32(raw, static_cast<uint32_t>(entry.size()));
    raw.insert(raw.end(), entry.begin(), entry.end());
    const std::vector<uint8_t> garbage(40, 0x5A);
    AppendU32(raw, static_cast<uint32_t>(garbage.size()));
    raw.insert(raw.end(), garbage.begin(), garbage.end());
    assert(BrushFileBytes(presets[2], entry, Z_NO_COMPRESSION));
    AppendU32(raw, static_cast<uint32_t>(entry.size()));
    raw.insert(raw.end(), entry.begin(), entry.end());

    const std::vector<uint8_t> bytes = PackFromRaw(raw, 3);
    const BrushPackReadResult back = ParseBrushPackBytes(bytes.data(), bytes.size());
    assert(back.ok && back.skipped_invalid == 1);
    assert(back.presets.size() == 2);
    assert(back.presets[0].id == "user_a" && back.presets[1].id == "user_c");
}

} // namespace

int main(int, char**) {
    TestRoundTrip();
    TestSmallerThanSeparateFiles();
    TestRejectsCorrupt();
    TestSkipsBadEntry();
    std::cout << "BrushPack OK\n";
    return 0;
}
