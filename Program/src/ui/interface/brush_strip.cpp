#include "brush_strip.hpp"

#include "../brush/brush_palette_widget.hpp"
#include "../common/ui_text.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include <QEvent>
#include <QMenu>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kButtonHeightPx = 32;
constexpr int kMaxNamePx = 92;
constexpr int kMoreWidthPx = 30;
constexpr int kSpacingPx = 2;
constexpr int kBrushIconPx = 16;
constexpr int kKeptWidthPx = 340;   // uns três favoritos, mesmo com muitos documentos abertos

} // namespace

BrushStrip::BrushStrip(ToolPanelWidget& panel, QWidget* parent) : QWidget(parent), panel_(panel) {
    setObjectName(QStringLiteral("zoneBrushStrip"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    more_ = new PieceButton(QStringLiteral("abrir"), QString(), UiText::tr("Todos os favoritos"), this);
    more_->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(more_);
    connect(menu, &QMenu::aboutToShow, this, &BrushStrip::FillMenu);
    more_->setMenu(menu);
    more_->hide();
    invite_ = new PieceButton(QStringLiteral("pinc"), QString(),
                              UiText::tr("Marque a estrela de um pincel para tê-lo sempre aqui"), this);
    invite_->hide();
    connect(invite_, &QToolButton::clicked, this, [this]() { emit brushesWanted(invite_); });
    connect(&panel.BrushPalette(), &BrushPaletteWidget::selectionChanged, this, &BrushStrip::Refresh);
    connect(panel.GetToolStrip(), &ToolStripWidget::favoritesChanged, this, &BrushStrip::Refresh);
    connect(&panel.BrushPalette(), &BrushPaletteWidget::brushPresetModified, this, &BrushStrip::Refresh);
}

QSize BrushStrip::sizeHint() const {
    return {wanted_width_, kButtonHeightPx};   // só o que os favoritos ocupam: a sobra é das abas
}

QSize BrushStrip::minimumSizeHint() const {
    return {std::min({wanted_width_, room_, kKeptWidthPx}), kButtonHeightPx};
}

int BrushStrip::ComfortableWidth() const {
    return std::min(wanted_width_, kKeptWidthPx);
}

void BrushStrip::SetRoom(int px) {
    if (room_ != px) {
        room_ = px;
        setMaximumWidth(px);   // sem sobra, some: não rouba o lugar das abas
        updateGeometry();
    }
}

void BrushStrip::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    Refresh();
}

void BrushStrip::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    Refresh();
}

void BrushStrip::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange) {
        Refresh();   // a letra do tema muda a largura dos nomes
    }
}

QToolButton* BrushStrip::ButtonAt(size_t position) {
    while (buttons_.size() <= position) {
        QToolButton* button = MakeBarButton(QString(), QString(), this);
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(kBrushIconPx, kBrushIconPx));
        connect(button, &QToolButton::clicked, this, [this, button]() {
            button->setChecked(true);   // clicar no que já está em uso não o apaga
            panel_.BrushPalette().SelectPresetById(button->property("brush").toString().toStdString());
        });
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QWidget::customContextMenuRequested, this,
                [this, button](const QPoint& pos) { OfferRemoval(*button, pos); });
        buttons_.push_back(button);
    }
    return buttons_[position];
}

void BrushStrip::OfferRemoval(QToolButton& button, const QPoint& pos) {
    QMenu menu(this);
    menu.addAction(UiText::tr("Tirar dos Favoritos"), this, [this, id = button.property("brush").toString()]() {
        panel_.GetToolStrip()->RemoveFavorite(id);
    });
    menu.exec(button.mapToGlobal(pos));
}

void BrushStrip::ShowBrush(QToolButton& button, const BrushCellWidget::Content& brush) {
    button.setProperty("brush", brush.preset_id);
    button.setIcon(brush.icon);
    button.setText(button.fontMetrics().elidedText(brush.display_name, Qt::ElideRight, kMaxNamePx));
    button.setToolTip(brush.tooltip.isEmpty() ? brush.display_name : brush.tooltip);
    button.setAccessibleName(brush.display_name);
    button.setChecked(brush.preset_idx == panel_.BrushPalette().ActivePresetIdx());
}

std::vector<BrushCellWidget::Content> BrushStrip::Favorites() const {
    return BrushPaletteWidget::BrushesWithIds(panel_.GetToolStrip()->Favorites());
}

int BrushStrip::ShowFitting(const std::vector<BrushCellWidget::Content>& brushes) {
    int used = 0;
    int shown = 0;
    for (size_t i = 0; i < brushes.size(); ++i) {
        QToolButton* button = ButtonAt(i);
        ShowBrush(*button, brushes[i]);
        used += button->sizeHint().width() + kSpacingPx;
        const bool last = i + 1 == brushes.size();
        if (used + (last ? 0 : kMoreWidthPx) <= width()) {
            shown = static_cast<int>(i) + 1;
        }
    }
    if (const int wanted = std::max(used, kMoreWidthPx); wanted != wanted_width_) {
        wanted_width_ = wanted;
        updateGeometry();
    }
    return shown;
}

void BrushStrip::Refresh() {
    if (!isVisible()) {
        return;   // guardada: atualiza quando voltar a aparecer
    }
    const std::vector<BrushCellWidget::Content> brushes = Favorites();
    PlaceButtons(ShowFitting(brushes), static_cast<int>(brushes.size()));
}

void BrushStrip::PlaceButtons(int shown, int count) {
    const int top = (height() - kButtonHeightPx) / 2;
    int x = 0;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const bool used = static_cast<int>(i) < shown;
        buttons_[i]->setVisible(used);
        if (used) {
            const int button_width = buttons_[i]->sizeHint().width();
            buttons_[i]->setGeometry(x, top, button_width, kButtonHeightPx);
            x += button_width + kSpacingPx;
        }
    }
    more_->setGeometry(x, top, kMoreWidthPx, kButtonHeightPx);
    more_->setVisible(shown < count && x + kMoreWidthPx <= width());
    invite_->setGeometry(0, top, kMoreWidthPx, kButtonHeightPx);
    invite_->setVisible(count == 0 && kMoreWidthPx <= width());
}

void BrushStrip::FillMenu() {
    QMenu* menu = more_->menu();
    menu->clear();
    for (const BrushCellWidget::Content& brush : Favorites()) {
        const bool active = brush.preset_idx == panel_.BrushPalette().ActivePresetIdx();
        QAction* action = menu->addAction(brush.icon, brush.display_name);
        action->setCheckable(active);   // o ícone fica no lugar do quadradinho nos demais
        action->setChecked(active);
        connect(action, &QAction::triggered, this, [this, id = brush.preset_id.toStdString()]() {
            panel_.BrushPalette().SelectPresetById(id);
        });
    }
}

} // namespace Draw::Zones
