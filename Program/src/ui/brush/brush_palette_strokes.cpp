// A paleta nas interfaces por zonas: cada célula mostra o traço do pincel, desenhado pelo motor de
// verdade. Só os que estão à vista têm imagem: com centenas de pincéis, a memória continua a de uma tela.

#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "brush_palette_widget.hpp"
#include "brush_sample.hpp"
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

constexpr int kGridGapPx = 4;
constexpr int kStrokeWaitMs = 60;

QString PlainScrollStyle() {
    return QStringLiteral("QScrollArea { background: transparent; border: none; }");
}

} // namespace

void BrushPaletteWidget::UseStrokeLook(StrokeParamsSource params_of) {
    stroke_params_of_ = std::move(params_of);
    LiveTheme::Style(*scroll_area_, PlainScrollStyle);
    LiveTheme::Style(*grid_container_, []() { return QStringLiteral("background: transparent;"); });
    grid_layout_->setSpacing(kGridGapPx);
    stroke_wait_.setSingleShot(true);
    stroke_wait_.setInterval(kStrokeWaitMs);
    stroke_look_ = new QObject(this);
    connect(&stroke_wait_, &QTimer::timeout, stroke_look_, [this]() { StartDrawingStrokes(); });
    stroke_drawer_.setInterval(0);
    connect(&stroke_drawer_, &QTimer::timeout, stroke_look_, [this]() { DrawNextStroke(); });
    LiveTheme::OnChange(*stroke_look_, [this]() {   // a tinta é a cor do texto
        for (BrushCellWidget* cell : cells_) {
            cell->AskStroke();
        }
    });
    for (BrushCellWidget* cell : cells_) {
        MakeCellShowStroke(*cell);
    }
    UpdatePreview();
}

void BrushPaletteWidget::LeaveStrokeLook() {
    delete std::exchange(stroke_look_, nullptr);
    stroke_wait_.stop();
    stroke_drawer_.stop();
    stroke_params_of_ = nullptr;
    StyleIconGrid();
    // Células novas: as de traço têm outra altura e guardam a imagem.
    qDeleteAll(cells_);
    cells_.clear();
    RebuildGridCells();
    UpdatePreview();
}

// Quem pede é a própria célula, ao se pintar sem traço: vale para gaveta que desliza, rolagem e largura.
void BrushPaletteWidget::MakeCellShowStroke(BrushCellWidget& cell) {
    cell.UseStrokeLook();
    connect(&cell, &BrushCellWidget::strokeNeeded, this, [this]() {
        if (!stroke_wait_.isActive()) {
            stroke_wait_.start();
        }
    });
}

// Os ajustes do pincel em uso mudaram: só o traço dele muda.
void BrushPaletteWidget::AskActiveStroke() {
    if (!stroke_params_of_) {
        return;
    }
    for (size_t i = 0; i < shown_cells_; ++i) {
        if (cells_[i]->IsSelected()) {
            cells_[i]->AskStroke();
        }
    }
}

void BrushPaletteWidget::DropHiddenStrokes() {
    for (BrushCellWidget* cell : cells_) {
        if (cell->ShowsStroke() && cell->visibleRegion().isEmpty()) {
            cell->DropStroke();
        }
    }
}

void BrushPaletteWidget::StartDrawingStrokes() {
    DropHiddenStrokes();
    stroke_drawer_.start();
}

void BrushPaletteWidget::DrawNextStroke() {
    const auto next = std::find_if(cells_.begin(), cells_.end(), [](const BrushCellWidget* cell) {
        return cell->WantsStroke() && !cell->visibleRegion().isEmpty();
    });
    if (next == cells_.end()) {
        stroke_drawer_.stop();
        DropHiddenStrokes();   // a lista pode ter rolado enquanto os últimos eram desenhados
        return;
    }
    const std::optional<BrushParams> params = stroke_params_of_((*next)->Shown());
    const QColor ink(Theme::Active().colors.text.primary);
    (*next)->SetStroke(params ? BrushSample(*params, (*next)->StrokeSize(), ink, devicePixelRatioF()) : QPixmap());
}

} // namespace Draw
