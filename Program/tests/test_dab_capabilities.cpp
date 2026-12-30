// docs/GPU.md, P2: o motor diz o que cada traço usa, o acelerador diz o que sabe fazer, e o traço
// só sai do processador se nada faltar. Aqui o acelerador é de mentira (não pinta nada): o teste
// confere a negociação, não o pixel. O que não foi declarado fica no processador, com o documento
// idêntico ao de um motor sem acelerador.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/dab_accelerator.hpp"
#include "../src/brush/stroke_route.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <algorithm>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 512;
constexpr DabFeatures kEverything = ~DabFeatures{0};

// Registra o que o motor pediu; nunca aceita um traço (o motor segue no processador).
class RecordingAccelerator final : public DabAccelerator {
public:
    explicit RecordingAccelerator(DabFeatures capabilities) : capabilities_(capabilities) {}

    bool BeginStroke(const BrushParams&, const Canvas&, const Selection&, SparseGrid&) override {
        ++offered;
        return false;
    }
    void AbsorbMixPatch(const MixPatchAbsorb&) override { assert(false && "traço recusado não absorve"); }
    void Stamp(const DabContext&, const std::vector<TileWorkItem>&) override { assert(false && "traço recusado não carimba"); }
    [[nodiscard]] Color32 ReadPixel(int32_t, int32_t) override { return Color32::Transparent(); }
    void Flush() override {}
    void EndStroke() override { assert(false && "traço recusado não termina no acelerador"); }
    [[nodiscard]] DabFeatures Capabilities() const noexcept override { return capabilities_; }
    void StrokeDeclined(DabFeatures why, std::string_view) override {
        ++declined;
        missing = why;
    }

    int offered = 0;
    int declined = 0;
    DabFeatures missing = 0;

private:
    DabFeatures capabilities_;
};

std::shared_ptr<Canvas> MakeSheet() {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 72.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            std::fill_n(layer->Grid().GetOrCreateTile(tx, ty)->Data(), Tile::PIXEL_COUNT,
                        Color32(static_cast<uint8_t>(60 + tx * 80), static_cast<uint8_t>(90 + ty * 70), 170, 255));
        }
    }
    layer->BumpRevision();
    return canvas;
}

uint64_t Paint(const BrushParams& params, DabAccelerator* accelerator, DabFeatures context = 0) {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(accelerator, context);
    engine.BeginStroke(*canvas, StrokePoint(Vec2(120, 200), 1.0, 0.0, 0.0, 0.0));
    assert(!engine.IsStrokeAccelerated());
    engine.UpdateStroke(*canvas, StrokePoint(Vec2(380, 300), 0.8, 0.0, 0.0, 30.0));
    engine.EndStroke(*canvas);
    return TestHash::HashCanvasPixels(*canvas);
}

BrushParams MixSmudge() {
    BrushParams params;
    params.mode = BrushPaintMode::Smudge;
    params.mix_mode = ColorMixMode::Pigment;
    params.smudge_paint = 0.2;
    params.size = 80;
    return params;
}

// Teste 1: acelerador que não declara nada nunca recebe um traço, seja qual for o pincel de fábrica,
// e o documento sai igual ao do motor sem acelerador.
void TestNothingDeclaredStaysOnCpu() {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    assert(!presets.empty());
    for (const BrushPreset& preset : presets) {
        RecordingAccelerator none(0);
        const uint64_t with = Paint(preset.params, &none);
        assert(none.offered == 0);
        assert(none.declined == 1 && none.missing != 0);
        assert(with == Paint(preset.params, nullptr));
    }
    std::cout << "Teste 1: sem capacidade declarada, " << presets.size() << " pinceis de fabrica ficam no processador. OK\n";
}

// Teste 2: o que o traço usa vira requisito, um por um.
void TestRequirementsFollowTheStroke() {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    Layer& layer = *canvas->ActiveLayer();
    BrushParams smudge = MixSmudge();
    DabFeatures needs = StrokeRequirements(smudge, *canvas, layer, false, 0);
    assert(needs == (DabFeature::SmudgeMixPatch | DabFeature::MixPigment | DabFeature::PaintLoad));

    smudge.smudge_tip_mix = 0.5;
    assert(HasFeature(StrokeRequirements(smudge, *canvas, layer, false, 0), DabFeature::TipMix));
    smudge.smudge_tip_mix = 0;

    BrushParams plain;
    plain.mode = BrushPaintMode::Smudge;
    needs = StrokeRequirements(plain, *canvas, layer, false, 0);
    assert(HasFeature(needs, DabFeature::SmudgePlain) && !HasFeature(needs, DabFeature::SmudgeMixPatch));

    BrushParams pen;
    needs = StrokeRequirements(pen, *canvas, layer, false, 0);
    assert(HasFeature(needs, DabFeature::ModeColor) && !HasFeature(needs, DabFeature::MixPigment));

    canvas->GetSelection().SelectRect(RectI(10, 10, 200, 200));
    assert(HasFeature(StrokeRequirements(smudge, *canvas, layer, false, 0), DabFeature::Selection));
    canvas->GetSelection().Clear();
    layer.SetLockTransparency(true);
    assert(HasFeature(StrokeRequirements(smudge, *canvas, layer, false, 0), DabFeature::LockedAlpha));
    layer.SetLockTransparency(false);
    assert(HasFeature(StrokeRequirements(smudge, *canvas, layer, true, 0), DabFeature::MaskTarget));
    needs = StrokeRequirements(smudge, *canvas, layer, false, DabFeature::MirroredCopies | DabFeature::RoomSession);
    assert(HasFeature(needs, DabFeature::MirroredCopies) && HasFeature(needs, DabFeature::RoomSession));
    // Pincel que carrega tinta: declara o modo real e CarryInk (a combinação é de AssessStroke).
    BrushParams carry;
    carry.mode = BrushPaintMode::Color;
    carry.carry_ink = true;
    needs = StrokeRequirements(carry, *canvas, layer, false, 0);
    assert(HasFeature(needs, DabFeature::ModeColor) && HasFeature(needs, DabFeature::CarryInk));
    std::cout << "Teste 2: cada recurso usado vira requisito. OK\n";
}

// Teste 3: o traço só é oferecido quando NADA falta; faltando um recurso, o aviso diz qual.
void TestOfferedOnlyWhenNothingIsMissing() {
    const BrushParams smudge = MixSmudge();
    RecordingAccelerator all(kEverything);
    Paint(smudge, &all);
    assert(all.offered == 1 && all.declined == 0);

    const DabFeatures enough = DabFeature::SmudgeMixPatch | DabFeature::MixPigment | DabFeature::PaintLoad;
    RecordingAccelerator exact(enough);
    Paint(smudge, &exact);
    assert(exact.offered == 1 && exact.declined == 0);

    RecordingAccelerator no_pigment(DabFeature::SmudgeMixPatch | DabFeature::PaintLoad);
    Paint(smudge, &no_pigment);
    assert(no_pigment.offered == 0 && no_pigment.declined == 1);
    assert(no_pigment.missing == static_cast<DabFeatures>(DabFeature::MixPigment));
    assert(std::string(FirstFeatureName(no_pigment.missing)) == "mistura de pigmento");

    RecordingAccelerator in_room(enough);
    Paint(smudge, &in_room, static_cast<DabFeatures>(DabFeature::RoomSession));
    assert(in_room.offered == 0 && in_room.missing == static_cast<DabFeatures>(DabFeature::RoomSession));
    assert(std::string(FirstFeatureName(in_room.missing)) == "dentro de uma sala");

    // Todo recurso tem nome: nenhum bit fica sem diagnóstico.
    for (int bit = 0; bit < kDabFeatureCount; ++bit) {
        assert(std::string(FirstFeatureName(DabFeatures{1} << bit)).size() > 0);
    }
    assert(std::string(FirstFeatureName(0)).empty());
    std::cout << "Teste 3: so e oferecido o traco a que nada falta; o aviso diz o que faltou. OK\n";
}

// Teste 4: a mesma decisão responde quem pinta o traço e por quê (motor, segundo plano e HUD).
void TestRouteDecision() {
    auto canvas = MakeSheet();
    Layer& layer = *canvas->ActiveLayer();
    const BrushParams smudge = MixSmudge();
    const DabFeatures enough = DabFeature::SmudgeMixPatch | DabFeature::MixPigment | DabFeature::PaintLoad;
    RecordingAccelerator all(enough);
    StrokeRoute route = DecideStrokeRoute({smudge, *canvas, layer, false, 0, &all, false});
    assert(route.painter == StrokePainter::Gpu && route.missing == 0 && !route.reason.empty());

    RecordingAccelerator none(0);
    route = DecideStrokeRoute({smudge, *canvas, layer, false, 0, &none, true});
    assert(route.painter == StrokePainter::Worker && route.missing != 0);
    route = DecideStrokeRoute({smudge, *canvas, layer, false, 0, &none, false});
    assert(route.painter == StrokePainter::Cpu && route.missing != 0);

    // Recusa por limite/combinação (sem recurso faltando) fica no processador da janela, não no
    // trabalhador: é a mesma regra do teste 4 do GpuResidentUi.
    class RefusingAccelerator final : public DabAccelerator {
    public:
        bool BeginStroke(const BrushParams&, const Canvas&, const Selection&, SparseGrid&) override { return false; }
        void AbsorbMixPatch(const MixPatchAbsorb&) override {}
        void Stamp(const DabContext&, const std::vector<TileWorkItem>&) override {}
        [[nodiscard]] Color32 ReadPixel(int32_t, int32_t) override { return Color32::Transparent(); }
        void Flush() override {}
        void EndStroke() override {}
        [[nodiscard]] DabFeatures Capabilities() const noexcept override { return kEverything; }
        [[nodiscard]] StrokeAssessment AssessStroke(const BrushParams&, const Canvas&, const Layer&, bool,
                                                   DabFeatures) const override {
            StrokeAssessment refused;
            refused.reason = "teto de memoria";
            return refused;
        }
    };
    RefusingAccelerator refusing;
    route = DecideStrokeRoute({smudge, *canvas, layer, false, 0, &refusing, true});
    assert(route.painter == StrokePainter::Cpu && route.missing == 0 &&
           route.reason == "teto de memoria");
    std::cout << "Teste 4: DecideStrokeRoute responde quem pinta e por que, igual para motor/worker/HUD. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestNothingDeclaredStaysOnCpu();
    TestRequirementsFollowTheStroke();
    TestOfferedOnlyWhenNothingIsMissing();
    TestRouteDecision();
    std::cout << "DabCapabilities: OK\n";
    return 0;
}
