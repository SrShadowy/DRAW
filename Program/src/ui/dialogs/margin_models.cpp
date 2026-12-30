#include "margin_models.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"
#include <QComboBox>
#include <QSignalBlocker>
#include <array>
#include <string>

namespace Draw::MarginModels {

namespace {

constexpr int kNoModel = -1;

SheetMargins Millimeters(double vertical, double horizontal, double bleed) {
    return SheetMargins{MarginUnit::Millimeters, vertical, vertical, horizontal, horizontal, bleed};
}

// Página de mangá pelas medidas do papel de manuscrito: o corte, o quadro interno no meio dele e a sangria.
struct MangaPage {
    double cut_width, cut_height;
    double frame_width, frame_height;
    double bleed;
};

SheetMargins MangaMargins(const MangaPage& page) {
    return Millimeters((page.cut_height - page.frame_height) / 2, (page.cut_width - page.frame_width) / 2, page.bleed);
}

// A4, A5 e B5: margem comum de impressão, escolha nossa. Mangá: papel de manuscrito
// japonês, para livro (sai em B5) e para revista (papel B4). Fontes e ressalva no done.md, F41i.
const std::array<MarginTemplate, 5>& BuiltIns() {
    static const std::array<MarginTemplate, 5> models = {{
        {DRAW_UI_TEXT("Draw::UiText", "A4: 20 mm em volta"), Millimeters(20, 20, 0)},
        {DRAW_UI_TEXT("Draw::UiText", "A5: 15 mm em volta"), Millimeters(15, 15, 0)},
        {DRAW_UI_TEXT("Draw::UiText", "B5: 15 mm em volta"), Millimeters(15, 15, 0)},
        {DRAW_UI_TEXT("Draw::UiText", "Mangá B5: corte e quadro interno"), MangaMargins({182, 257, 150, 220, 3})},
        {DRAW_UI_TEXT("Draw::UiText", "Mangá B4: corte e quadro interno"), MangaMargins({220, 310, 180, 270, 5})},
    }};
    return models;
}

} // namespace

const SheetMargins& Margins(BuiltIn model) {
    return BuiltIns()[static_cast<size_t>(model)].margins;
}

void Fill(QComboBox& combo, const QString& first, const std::vector<MarginTemplate>& own) {
    const QSignalBlocker blocker(combo);
    combo.clear();
    combo.addItem(first, kNoModel);
    int index = 0;
    for (const MarginTemplate& model : BuiltIns()) {
        combo.addItem(UiText::tr(model.name.c_str()), index++);
    }
    for (const MarginTemplate& model : own) {
        combo.addItem(QString::fromStdString(model.name), index++);
    }
}

const MarginTemplate* Chosen(const QComboBox& combo, const std::vector<MarginTemplate>& own, bool* is_own) {
    const int index = combo.currentData().toInt();
    const int built_in = static_cast<int>(BuiltIns().size());
    if (is_own) {
        *is_own = index >= built_in;
    }
    if (index < 0 || index >= built_in + static_cast<int>(own.size())) {
        return nullptr;
    }
    return index < built_in ? &BuiltIns()[static_cast<size_t>(index)] : &own[static_cast<size_t>(index - built_in)];
}

void Select(QComboBox& combo, const SheetMargins& margins, const std::vector<MarginTemplate>& own) {
    const QSignalBlocker blocker(combo);
    // Do fim para o começo: o modelo da pessoa vale antes do de fábrica com as mesmas medidas.
    for (int i = combo.count() - 1; i > 0; --i) {
        combo.setCurrentIndex(i);
        const MarginTemplate* model = Chosen(combo, own);
        if (model && model->margins == margins) {
            return;
        }
    }
    combo.setCurrentIndex(0);
}

} // namespace Draw::MarginModels
