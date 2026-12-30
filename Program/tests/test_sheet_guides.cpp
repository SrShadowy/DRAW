// F41h/F41i — modelo das linhas-guia e das margens, sem janela: encaixe de ponto e de caixa, medidas em
// px/mm/cm pelo DPI da folha, linhas que seguem o desenho no recorte, no giro e no espelho (e voltam ao
// desfazer), e o anexo do settings.bin (ida e volta, corrompido, cortado, medidas inválidas).
#include "../src/io/user_settings_guides_io.hpp"
#include "../src/tools/sheet_guides.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <vector>

using namespace Draw;

namespace {

constexpr double kEps = 1e-9;

bool Near(double a, double b) {
    return std::abs(a - b) < kEps;
}

void TestSnap() {
    std::cout << "[1] encaixe de ponto e de caixa" << std::endl;
    const SnapLines lines{{100, 200}, {50}};
    Vec2 p = SnapPoint(lines, Vec2(104, 70), 8);
    assert(p.x == 100 && p.y == 70);   // x perto da guia, y longe
    p = SnapPoint(lines, Vec2(109, 58), 8);
    assert(p.x == 109 && p.y == 50);
    assert(SnapDelta({100, 110}, 106, 8) == 4);   // a mais próxima ganha

    // Borda esquerda, borda direita e centro, cada um por sua vez.
    assert(SnapBoxDelta(lines, {97, 300, 137, 340}, 8).x == 3);
    assert(SnapBoxDelta(lines, {165, 300, 205, 340}, 8).x == -5);
    assert(SnapBoxDelta(lines, {60, 300, 146, 340}, 8).x == -3);
    const Vec2 none = SnapBoxDelta(lines, {300, 300, 340, 340}, 8);
    assert(none.x == 0 && none.y == 0);
}

void TestMargins() {
    std::cout << "[2] margens em mm e cm pelo DPI, sangria, medida que não cabe" << std::endl;
    SheetMargins m{MarginUnit::Millimeters, 25.4, 12.7, 2.54, 5.08, 0};
    MarginLines lines = MarginLinesOf(m, 1000, 2000, 300);
    assert(!lines.cut && lines.safe);
    assert(lines.safe->x0 == 30 && lines.safe->y0 == 300 && lines.safe->x1 == 940 && lines.safe->y1 == 1850);
    // Outro DPI, as mesmas medidas: as linhas se refazem.
    assert(MarginLinesOf(m, 1000, 2000, 100).safe->y0 == 100);
    assert(Near(MarginUnitPx(MarginUnit::Centimeters, 254), 100) && MarginUnitPx(MarginUnit::Pixels, 300) == 1);

    // Com sangria, as margens contam da linha de corte.
    m = SheetMargins{MarginUnit::Pixels, 10, 10, 20, 20, 5};
    lines = MarginLinesOf(m, 200, 100, 72);
    assert(lines.cut->x0 == 5 && lines.cut->x1 == 195 && lines.safe->x0 == 25 && lines.safe->y1 == 85);
    assert(!MarginLinesOf(m, 40, 100, 72).safe && MarginLinesOf(m, 40, 100, 72).cut);
    m.top = std::numeric_limits<double>::quiet_NaN();
    assert(!m.Valid() && !MarginLinesOf(m, 200, 100, 72).safe);

    SheetGuides guides;
    guides.vertical = {70};
    guides.margins = SheetMargins{MarginUnit::Pixels, 10, 10, 20, 20, 0};
    assert((SnapLinesOf(guides, 200, 100, 72).x == std::vector<double>{70, 20, 180}));
}

void TestFollowsSheet() {
    std::cout << "[3] as linhas seguem o desenho e voltam ao desfazer" << std::endl;
    SheetGuides start;
    start.vertical = {30};
    start.horizontal = {10};
    start.margins = SheetMargins{MarginUnit::Pixels, 1, 2, 3, 4, 0};
    // Cada giro conferido por um ponto do canvas de 100 × 60 que passa pelas duas guias: (30, 10).
    struct Case {
        CanvasOrientation op;
        double x, y;
        SheetMargins margins;   // em cima, embaixo, esquerda, direita
    };
    const auto px = [](double t, double b, double l, double r) { return SheetMargins{MarginUnit::Pixels, t, b, l, r, 0}; };
    const Case cases[] = {
        {CanvasOrientation::RotateCw, 50, 30, px(3, 4, 2, 1)},
        {CanvasOrientation::RotateCcw, 10, 70, px(4, 3, 1, 2)},
        {CanvasOrientation::Rotate180, 70, 50, px(2, 1, 4, 3)},
        {CanvasOrientation::FlipHorizontal, 70, 10, px(1, 2, 4, 3)},
        {CanvasOrientation::FlipVertical, 30, 50, px(2, 1, 3, 4)},
    };
    for (const Case& c : cases) {
        SheetGuides guides = start;
        const SheetChange change{0, 0, c.op, 100, 60};
        ApplySheetChange(guides, change);
        assert(guides.vertical.front() == c.x && guides.horizontal.front() == c.y && guides.margins == c.margins);
        ApplySheetChange(guides, InverseOf(change));
        assert(guides.vertical == start.vertical && guides.horizontal == start.horizontal &&
               guides.margins == start.margins);
    }
    SheetGuides guides = start;
    const SheetChange crop{-20, -5, std::nullopt, 100, 60};
    ApplySheetChange(guides, crop);
    assert(guides.vertical.front() == 10 && guides.horizontal.front() == 5 && guides.margins == start.margins);
    ApplySheetChange(guides, InverseOf(crop));
    assert(guides.vertical == start.vertical);
}

std::vector<uint8_t> Bytes(const SheetGuideSettings& settings) {
    std::ostringstream out;
    UserSettingsGuidesIO::Write(out, settings);
    const std::string text = out.str();
    return {text.begin(), text.end()};
}

void TestStored() {
    std::cout << "[4] anexo do settings.bin" << std::endl;
    assert(Bytes(SheetGuideSettings{}).empty());   // padrão não grava nada
    SheetGuideSettings settings;
    settings.rulers = true;
    settings.snap = false;
    settings.templates = {{"Capa", SheetMargins{MarginUnit::Centimeters, 1, 2, 3, 4, 0.3}}, {"Quadrinho", {}}};
    std::vector<uint8_t> bytes = Bytes(settings);
    assert(UserSettingsGuidesIO::ChunkBytes(bytes.data(), bytes.size()) == bytes.size());
    SheetGuideSettings read;
    assert(UserSettingsGuidesIO::Read(bytes.data(), bytes.size(), read) && read == settings);

    // Todo byte trocado e todo corte: recusa e deixa o que havia.
    const SheetGuideSettings untouched;
    for (size_t i = 0; i < bytes.size(); ++i) {
        std::vector<uint8_t> broken = bytes;
        broken[i] ^= 0x5A;
        SheetGuideSettings out;
        assert(!UserSettingsGuidesIO::Read(broken.data(), broken.size(), out) && out == untouched);
        assert(!UserSettingsGuidesIO::Read(bytes.data(), i, out) && out == untouched);
    }

    SheetGuideSettings dirty;
    dirty.templates = {{"", {}}, {"A", {}}, {"A", SheetMargins{MarginUnit::Pixels, 1}},
                       {"B", SheetMargins{MarginUnit::Pixels, -1}}, {std::string(kMaxMarginTemplateNameBytes + 1, 'x'), {}}};
    UserSettingsGuidesIO::Sanitize(dirty);
    assert(dirty.templates.size() == 1 && dirty.templates[0].name == "A" && dirty.templates[0].margins.Empty());
    for (int i = 0; i < 40; ++i) {
        dirty.templates.push_back({std::to_string(i), {}});
    }
    UserSettingsGuidesIO::Sanitize(dirty);
    assert(dirty.templates.size() == kMaxMarginTemplates);
}

} // namespace

int main(int argc, char** argv) {
    TestSnap();
    TestMargins();
    TestFollowsSheet();
    TestStored();
    std::cout << "[PASS] SheetGuides: 4 verificações." << std::endl;
    return 0;
}
