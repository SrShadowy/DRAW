// F21a — catálogo de parâmetros do pincel: integridade, e os formatos (JSON dos presets, coop,
// estado da ferramenta) guardam EXATAMENTE os parâmetros que o catálogo diz que guardam.
#include "../src/brush/brush_param_catalog.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/io/brush_state_store.hpp"
#include "../src/net/coop_brush_wire.hpp"
#include "../src/net/coop_wire.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr double kQuarter = 0.25;
constexpr double kThreeQuarters = 0.75;
constexpr double kEighths = 8;          // grade das sondas em faixas pequenas (exata em float e no JSON)
constexpr double kWideRange = 10;       // faixa a partir da qual a sonda é inteira

// Ponto da faixa arredondado para um valor exato em 6 algarismos (o JSON grava com a precisão do
// ostream) e em float (o estado da ferramenta guarda float).
double SnapProbe(const BrushParamDesc& desc, double fraction) {
    double value = desc.min + (desc.max - desc.min) * fraction;
    if (desc.kind != BrushParamKind::Real || desc.max - desc.min >= kWideRange) {
        value = std::round(value);
    } else {
        value = std::round(value * kEighths) / kEighths;
    }
    return desc.Clamp(value);
}

// Um valor válido e diferente do padrão.
double ProbeValue(const BrushParamDesc& desc) {
    if (desc.kind == BrushParamKind::Toggle) {
        return desc.def != 0 ? 0 : 1;
    }
    const double value = SnapProbe(desc, kQuarter);
    return value != desc.def ? value : SnapProbe(desc, kThreeQuarters);
}

BrushParams ProbeParams() {
    BrushParams p;
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        desc.set(p, ProbeValue(desc));
    }
    return p;
}

// Depois da ida e volta: o que o formato guarda volta com o valor de teste; o resto fica no padrão.
void ExpectStoredExactly(const BrushParams& back, BrushParamStores store, const char* format) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        const bool stored = (desc.stores & store) != 0;
        const double expected = stored ? ProbeValue(desc) : desc.def;
        const double got = desc.get(back);
        const bool same = (store == kStoreToolState)
            ? static_cast<float>(got) == static_cast<float>(expected)
            : got == expected;
        if (!same) {
            std::cerr << format << ": " << desc.id << " = " << got << ", esperado " << expected << "\n";
        }
        assert(same);
    }
}

void TestIntegrity() {
    std::cout << "[1] catalogo: ordem, ids unicos, padroes e faixas\n";
    const auto catalog = BrushParamCatalog();
    assert(catalog.size() == kBrushParamCount);
    std::set<std::string> ids;
    const BrushParams defaults;
    for (size_t i = 0; i < catalog.size(); ++i) {
        const BrushParamDesc& desc = catalog[i];
        assert(static_cast<size_t>(desc.pid) == i);
        assert(&BrushParam(desc.pid) == &desc);
        assert(ids.insert(std::string(desc.id)).second);
        assert(FindBrushParam(desc.id) == &desc);
        assert(!desc.label.empty());
        assert(desc.min <= desc.max);
        assert(desc.def == desc.get(defaults));
        assert(desc.InRange(desc.def));
        assert(desc.modes != 0);
        assert(desc.stores != 0);
        if (desc.kind == BrushParamKind::Toggle) {
            assert(desc.min == 0 && desc.max == 1);
        }
        // Escolha com nomes: um nome por valor da faixa (o editor monta o combo daqui).
        if (!desc.choices.empty()) {
            assert(desc.kind == BrushParamKind::Choice);
            assert(desc.choices.size() == static_cast<size_t>(desc.max - desc.min) + 1);
        }
        assert(!BrushParamGroupLabel(desc.group).empty());
        BrushParams p;
        desc.set(p, ProbeValue(desc));
        assert(desc.get(p) == ProbeValue(desc) && ProbeValue(desc) != desc.def && desc.InRange(ProbeValue(desc)));
    }
    assert(FindBrushParam("nao_existe") == nullptr);
    // A mistura de cor vale exatamente onde o motor aceita ColorMixMode.
    for (int m = 0; m <= static_cast<int>(BrushPaintMode::Smudge); ++m) {
        const auto mode = static_cast<BrushPaintMode>(m);
        assert(BrushParam(BrushParamId::MixMode).AppliesTo(mode) == SupportsColorMix(mode));
    }
    assert(BrushParam(BrushParamId::SmudgePaint).AppliesTo(BrushPaintMode::Smudge));
    assert(!BrushParam(BrushParamId::SmudgePaint).AppliesTo(BrushPaintMode::Brush));
}

void TestPresetJson() {
    std::cout << "[2] JSON dos presets guarda os parametros marcados\n";
    BrushPreset preset;
    preset.id = "teste";
    preset.name = "Teste";
    preset.params = ProbeParams();
    const std::string path = "/tmp/opencode/test_brush_param_catalog.json";
    assert(SaveBrushPresetsJson(path, {preset}));
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 1);
    ExpectStoredExactly(back[0].params, kStorePresetJson, "JSON");

    // Enum fora da faixa mantém o valor atual (antes, "mode": 99 virava um modo inexistente).
    {
        std::ofstream(path, std::ios::binary)
            << R"([{"id":"x","params":{"mode":99,"mix_mode":7,"texture_mode":-1,"size":30}}])";
    }
    back.clear();
    assert(LoadBrushPresetsJson(path, back) && back.size() == 1);
    assert(back[0].params.mode == BrushPaintMode::Color);
    assert(back[0].params.mix_mode == ColorMixMode::Regular);
    assert(back[0].params.texture_mode == BrushTextureMode::Multiply);
    assert(back[0].params.size == 30);
    std::remove(path.c_str());
}

// Ids estáveis: um arquivo gravado antes da F21a (todas as chaves antigas) abre com cada valor no
// campo certo. Renomear um id do catálogo quebra este teste.
void TestOldJsonKeys() {
    std::cout << "[2b] JSON antigo: cada chave cai no campo certo\n";
    const std::string path = "/tmp/opencode/test_brush_param_catalog_old.json";
    {
        std::ofstream(path, std::ios::binary) << R"([{"id":"antigo","name":"Antigo","params":{
            "mode": 1, "size": 33, "min_size": 0.125, "density": 0.375, "min_density": 0.625,
            "hardness": 0.875, "blend": 0.25, "dilution": 0.75, "persistence": 0.5, "mix_mode": 2,
            "smudge_paint": 0.0625, "spacing": 0.1875, "tip_angle": 45, "follow_direction": true,
            "roundness": 0.3125, "scatter": 3, "dab_count": 4, "size_jitter": 0.4375,
            "opacity_jitter": 0.5625, "rotation_jitter": 90, "sketch": true, "sketch_line_width": 5,
            "sketch_offset": 0.6875, "sketch_density": 0.8125, "sketch_magnetify": false,
            "sketch_link_previous": false, "texture_mode": 1, "texture_strength": 0.9375,
            "texture_min_strength": 0.15625, "airbrush": true, "airbrush_rate": 60}}])";
    }
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 1);
    const BrushParams& p = back[0].params;
    assert(p.mode == BrushPaintMode::Brush && p.size == 33 && p.min_size_ratio == 0.125);
    assert(p.density == 0.375 && p.min_density_ratio == 0.625 && p.hardness == 0.875);
    assert(p.color_blending == 0.25 && p.dilution == 0.75 && p.persistence == 0.5);
    assert(p.mix_mode == ColorMixMode::Pigment && p.smudge_paint == 0.0625 && p.spacing == 0.1875);
    assert(p.tip_angle_deg == 45 && p.follow_direction && p.roundness == 0.3125);
    assert(p.scatter == 3 && p.dab_count == 4 && p.size_jitter == 0.4375);
    assert(p.opacity_jitter == 0.5625 && p.rotation_jitter_deg == 90 && p.sketch);
    assert(p.sketch_line_width == 5 && p.sketch_offset == 0.6875 && p.sketch_density == 0.8125);
    assert(!p.sketch_magnetify && !p.sketch_link_previous);
    assert(p.texture_mode == BrushTextureMode::Subtract && p.texture_strength == 0.9375);
    assert(p.texture_min_strength_ratio == 0.15625 && p.airbrush && p.airbrush_rate == 60);
    std::remove(path.c_str());
}

void TestCoop() {
    std::cout << "[3] coop guarda os parametros marcados\n";
    Coop::Writer writer;
    Coop::WriteParams(writer, ProbeParams());
    const Coop::Bytes bytes = writer.Take();
    Coop::Reader reader(bytes);
    BrushParams back;
    assert(Coop::ReadParams(reader, back));
    ExpectStoredExactly(back, kStoreCoop, "coop");
}

void TestToolState() {
    std::cout << "[4] estado da ferramenta guarda os parametros marcados (e preso a faixa)\n";
    const BrushStateRecord record = BrushStateStore::FromBrushParams(1, ProbeParams());
    BrushParams back;
    BrushStateStore::ApplyToBrushParams(record, back);
    ExpectStoredExactly(back, kStoreToolState, "estado");

    // Fora da faixa: preso aos limites do catálogo.
    BrushParams wild;
    wild.size = kMaxBrushSizePx * 2;
    wild.spacing = kMaxBrushSpacing * 2;
    wild.roundness = 0;
    wild.tip_angle_deg = -1;
    BrushParams clamped;
    BrushStateStore::ApplyToBrushParams(BrushStateStore::FromBrushParams(1, wild), clamped);
    assert(clamped.size == kMaxBrushSizePx);
    assert(clamped.spacing == kMaxBrushSpacing);
    assert(clamped.roundness == kMinBrushRoundness);
    assert(clamped.tip_angle_deg == 0);
}

} // namespace

int main(int, char**) {
    TestIntegrity();
    TestPresetJson();
    TestOldJsonKeys();
    TestCoop();
    TestToolState();
    std::cout << "OK\n";
    return 0;
}
