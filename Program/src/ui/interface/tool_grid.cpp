// As ferramentas em grade (ToolGrid, em small_pieces.hpp).
#include "small_pieces.hpp"

#include "../brush/brush_icon_factory.hpp"
#include "../brush/brush_preset_drag.hpp"
#include "../common/ui_text.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_order.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "../color/color_wheel_widget.hpp"
#include "color_chip.hpp"
#include "favorite_tools.hpp"
#include <QDropEvent>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kToolIconPx = 22;
constexpr int kIconCellPx = 38;
constexpr int kNamedCellWidthPx = 66;
constexpr int kNamedCellPaddingPx = 12;

} // namespace

ToolGrid::ToolGrid(ToolPanelWidget& panel, QWidget* parent) : QWidget(parent), panel_(panel) {
    setObjectName(QStringLiteral("zoneToolGrid"));
    ToolStripWidget* strip = panel.GetToolStrip();
    for (const StripFixedTool& tool : kStripFixedTools) {
        QToolButton* button = MakeBarButton(UiText::tr(ToolCategoryShortName(tool.category)),
                                            FixedToolTooltip(tool, nullptr), this);
        button->setIcon(BrushIconFactory::GetCategoryIcon(tool.category, kToolIconPx));
        button->setIconSize(QSize(kToolIconPx, kToolIconPx));
        button->setCheckable(true);
        button->setProperty("category", static_cast<int>(tool.category));
        // O mesmo caminho do clique na barra de sempre (ToolStripWidget::OnStripButtonClicked).
        connect(button, &QToolButton::clicked, strip, [this, strip, picked = &tool]() {
            strip->SetActiveCategory(picked->category);
            emit strip->toolSelected(picked->tool);
            emit strip->categorySelected(picked->category);
            SyncActive();
        });
        buttons_.push_back(button);
    }
    favorites_ = new FavoriteTools(panel, this);
    favorites_->hide();
    connect(&panel, &ToolPanelWidget::toolChanged, this, &ToolGrid::SyncActive);
    SetNames(true);
    SyncActive();
}

void ToolGrid::SetNames(bool shown) {
    names_ = shown;
    for (QToolButton* button : buttons_) {
        button->setToolButtonStyle(shown ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
    }
    updateGeometry();
    PlaceButtons();
}

void ToolGrid::SetSingleRow(bool single_row) {
    single_row_ = single_row;
    // A coluna prende a altura (ZoneFrame::FitColumn); na barra ela volta a ser livre.
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    updateGeometry();
    PlaceButtons();
}

void ToolGrid::ShowFavorites(bool shown) {
    favorites_->SetInUse(shown);
    setAcceptDrops(shown);
    PlaceButtons();
}

void ToolGrid::AddColorChip(ColorWheelWidget& wheel) {
    color_ = new ColorChip(wheel, this);
    connect(&wheel, &ColorWheelWidget::shownColorChanged, color_, qOverload<>(&QWidget::update));
    PlaceButtons();
}

void ToolGrid::ShowColorChip(bool shown) {
    color_shown_ = shown;
    PlaceButtons();
}

int ToolGrid::ColorHeight() const {
    return color_ && color_shown_ && !single_row_ ? color_->sizeHint().height() : 0;
}

const QToolButton* ToolGrid::ToolAt(const QPoint& pos) const {
    const auto found = std::find_if(buttons_.begin(), buttons_.end(),
                                    [&pos](const QToolButton* button) { return button->geometry().contains(pos); });
    return found == buttons_.end() ? nullptr : *found;
}

bool ToolGrid::Accepts(const QDropEvent& event) const {
    const QToolButton* tool = ToolAt(event.position().toPoint());
    return !BrushPresetIdFromMime(event.mimeData()).isEmpty() &&
           (!tool || IsPresetPlatformCategory(static_cast<ToolCategory>(tool->property("category").toInt())));
}

void ToolGrid::dragEnterEvent(QDragEnterEvent* event) {
    if (!BrushPresetIdFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();   // onde pode soltar, quem diz é o dragMoveEvent
    }
}

void ToolGrid::dragMoveEvent(QDragMoveEvent* event) {
    event->setAccepted(Accepts(*event));
}

void ToolGrid::dropEvent(QDropEvent* event) {
    if (!Accepts(*event)) {
        event->ignore();
        return;
    }
    // Aceito mesmo sem mudar nada: solto fora de um alvo, o favorito sairia da lista.
    event->acceptProposedAction();
    const QString id = BrushPresetIdFromMime(event->mimeData());
    const QPoint pos = event->position().toPoint();
    if (const QToolButton* tool = ToolAt(pos)) {
        emit panel_.GetToolStrip()->presetDroppedOnCategory(id, static_cast<ToolCategory>(tool->property("category").toInt()));
        return;
    }
    favorites_->Receive(id, favorites_->mapFrom(this, pos));
}

QSize ToolGrid::Cell() const {
    if (!names_) {
        return {kIconCellPx, kIconCellPx};
    }
    // Com a letra do tema: aumentou a letra, a casa cresce junto e o nome não é cortado.
    int widest = 0;
    for (const QToolButton* button : buttons_) {
        widest = std::max(widest, button->fontMetrics().horizontalAdvance(button->text()));
    }
    const int text_height = buttons_.empty() ? 0 : buttons_.front()->fontMetrics().height();
    return {std::max(kNamedCellWidthPx, widest + kNamedCellPaddingPx), kToolIconPx + text_height + kNamedCellPaddingPx};
}

int ToolGrid::Columns(int width) const {
    const int count = static_cast<int>(buttons_.size());
    return single_row_ ? count : std::clamp(width / Cell().width(), 1, count);
}

int ToolGrid::HeightFor(int width) const {
    const int columns = Columns(width);
    return ToolsHeight(columns) + favorites_->HeightFor(columns) + ColorHeight();
}

int ToolGrid::ToolsHeight(int columns) const {
    const int rows = (static_cast<int>(buttons_.size()) + columns - 1) / columns;
    return rows * Cell().height();
}

QSize ToolGrid::sizeHint() const {
    return single_row_ ? QSize(static_cast<int>(buttons_.size()) * Cell().width(), Cell().height()) : Cell();
}

QSize ToolGrid::minimumSizeHint() const {
    return sizeHint();
}

void ToolGrid::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    PlaceButtons();
}

void ToolGrid::PlaceButtons() {
    const int columns = Columns(width());
    const int cell_width = std::max(Cell().width(), single_row_ ? 0 : width() / columns);
    const int cell_height = single_row_ ? std::max(Cell().height(), height()) : Cell().height();
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const int index = static_cast<int>(i);
        buttons_[i]->setGeometry((index % columns) * cell_width, (index / columns) * cell_height,
                                 cell_width - 1, cell_height - 1);
    }
    if (favorites_ && favorites_->InUse()) {
        favorites_->setGeometry(0, ToolsHeight(columns), width(), favorites_->HeightFor(columns));
        favorites_->Place(columns, cell_width);
    }
    if (color_) {
        color_->setVisible(ColorHeight() > 0);
        color_->setGeometry(0, ToolsHeight(columns) + favorites_->HeightFor(columns), width() - 1, ColorHeight());
    }
}

void ToolGrid::SyncActive() {
    const int active = static_cast<int>(panel_.GetToolStrip()->ActiveCategory());
    for (QToolButton* button : buttons_) {
        button->setChecked(button->property("category").toInt() == active);
    }
}

} // namespace Draw::Zones
