#include "favorite_tools.hpp"

#include "../../brush/brush_manager.hpp"
#include "../brush/brush_palette_widget.hpp"
#include "../brush/brush_preset_drag.hpp"
#include "../brush/brush_sample.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "small_pieces.hpp"
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kCellHeightPx = 34;
constexpr int kStrokeHeightPx = 26;
constexpr int kStrokeSidePx = 4;
constexpr int kDividerPx = 9;        // o respiro com o risco no meio, entre as ferramentas e os favoritos
constexpr int kDividerMarginPx = 8;

} // namespace

FavoriteTools::FavoriteTools(ToolPanelWidget& panel, QWidget* parent) : QWidget(parent), panel_(panel) {
    setObjectName(QStringLiteral("zoneFavoriteTools"));
    drawer_.setInterval(0);
    connect(&drawer_, &QTimer::timeout, this, &FavoriteTools::DrawNext);
    connect(panel.GetToolStrip(), &ToolStripWidget::favoritesChanged, this, &FavoriteTools::Refresh);
    connect(&panel.BrushPalette(), &BrushPaletteWidget::selectionChanged, this, &FavoriteTools::SyncActive);
    connect(&panel.BrushPalette(), &BrushPaletteWidget::brushPresetModified, this, [this]() {
        Refresh();   // o nome também pode ter mudado
        RedrawAll();
    });
    LiveTheme::OnChange(*this, [this]() { RedrawAll(); });   // a tinta é a cor do texto
}

void FavoriteTools::SetInUse(bool in_use) {
    in_use_ = in_use;
    setVisible(in_use);
    Refresh();
}

int FavoriteTools::HeightFor(int columns) const {
    const int count = static_cast<int>(shortcuts_.size());
    return count == 0 ? 0 : kDividerPx + (count + columns - 1) / columns * kCellHeightPx;
}

void FavoriteTools::Place(int columns, int cell_width) {
    columns_ = columns;
    const QSize stroke(std::max(1, cell_width - 2 * kStrokeSidePx), kStrokeHeightPx);
    for (size_t i = 0; i < shortcuts_.size(); ++i) {
        const int index = static_cast<int>(i);
        QToolButton& button = *shortcuts_[i].button;
        button.setGeometry((index % columns) * cell_width, kDividerPx + (index / columns) * kCellHeightPx,
                           cell_width - 1, kCellHeightPx - 1);
        if (button.iconSize() != stroke) {
            button.setIconSize(stroke);
            shortcuts_[i].drawn = false;
        }
    }
    drawer_.start();
}

std::vector<QToolButton*> FavoriteTools::Buttons() const {
    std::vector<QToolButton*> buttons;
    for (const Shortcut& shortcut : shortcuts_) {
        buttons.push_back(shortcut.button);
    }
    return buttons;
}

QToolButton* FavoriteTools::MakeButton() {
    QToolButton* button = MakeBarButton(QString(), QString(), this);
    button->setCheckable(true);
    button->installEventFilter(this);
    connect(button, &QToolButton::clicked, this, [this, button]() {
        // O mesmo caminho do clique na barra de sempre.
        emit panel_.GetToolStrip()->favoriteSelected(button->property("brush").toString());
        SyncActive();
    });
    button->show();
    return button;
}

void FavoriteTools::Refresh() {
    const auto brushes = in_use_ ? BrushPaletteWidget::BrushesWithIds(panel_.GetToolStrip()->Favorites())
                                 : std::vector<BrushCellWidget::Content>();
    while (shortcuts_.size() > brushes.size()) {
        shortcuts_.back().button->hide();
        shortcuts_.back().button->deleteLater();   // pode ser o do menu que acabou de tirá-lo
        shortcuts_.pop_back();
    }
    while (shortcuts_.size() < brushes.size()) {
        shortcuts_.push_back({MakeButton(), {}, false});
    }
    for (size_t i = 0; i < brushes.size(); ++i) {
        Shortcut& shortcut = shortcuts_[i];
        shortcut.drawn = shortcut.drawn && shortcut.brush.preset_id == brushes[i].preset_id;
        shortcut.brush = brushes[i];
        shortcut.button->setProperty("brush", brushes[i].preset_id);
        shortcut.button->setAccessibleName(brushes[i].display_name);
        shortcut.button->setToolTip(
            brushes[i].display_name +
            UiText::tr("\nClique para usar; arraste para reordenar; clique direito abre o menu."));
    }
    SyncActive();
    drawer_.start();
}

void FavoriteTools::SyncActive() {
    const int active = panel_.BrushPalette().ActivePresetIdx();
    for (const Shortcut& shortcut : shortcuts_) {
        shortcut.button->setChecked(shortcut.brush.preset_idx == active);
    }
}

void FavoriteTools::RedrawAll() {
    for (Shortcut& shortcut : shortcuts_) {
        shortcut.drawn = false;
    }
    drawer_.start();
}

void FavoriteTools::DrawNext() {
    const auto next = std::find_if(shortcuts_.begin(), shortcuts_.end(), [](const Shortcut& s) { return !s.drawn; });
    if (!isVisible() || next == shortcuts_.end()) {
        drawer_.stop();
        return;
    }
    next->drawn = true;
    const QPixmap stroke = StrokeOf(*next);
    next->button->setIcon(stroke.isNull() ? next->brush.icon : QIcon(stroke));
}

// Vazio: vale o ícone. É o caso de quem escolheu uma imagem própria para o pincel.
QPixmap FavoriteTools::StrokeOf(const Shortcut& shortcut) const {
    const BrushPreset* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(shortcut.brush.preset_idx));
    const auto params = panel_.StrokeParamsOf(shortcut.brush);
    if (!preset || !preset->icon_image.empty() || !params) {
        return {};
    }
    const QColor ink(Theme::Active().colors.text.primary);
    return BrushSample(*params, shortcut.button->iconSize(), ink, devicePixelRatioF());
}

void FavoriteTools::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    drawer_.start();
}

void FavoriteTools::paintEvent(QPaintEvent*) {
    if (!shortcuts_.empty()) {
        QPainter painter(this);
        painter.setPen(QColor(Theme::Active().colors.border.subtle));
        painter.drawLine(kDividerMarginPx, kDividerPx / 2, width() - kDividerMarginPx, kDividerPx / 2);
    }
}

bool FavoriteTools::eventFilter(QObject* watched, QEvent* event) {
    const auto found = std::find_if(shortcuts_.begin(), shortcuts_.end(),
                                    [watched](const Shortcut& s) { return s.button == watched; });
    if (found == shortcuts_.end()) {
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::ContextMenu) {
        if (QMenu* menu = panel_.GetToolStrip()->CreateFavoriteMenu(found->brush.preset_id)) {
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->popup(static_cast<QContextMenuEvent*>(event)->globalPos());
        }
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        pressed_at_ = static_cast<QMouseEvent*>(event)->position().toPoint();
    }
    if (event->type() == QEvent::MouseMove && found->button->isDown()) {
        const QPoint pos = static_cast<QMouseEvent*>(event)->position().toPoint();
        if ((pos - pressed_at_).manhattanLength() >= QApplication::startDragDistance()) {
            DragAway(*found);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FavoriteTools::DragAway(const Shortcut& shortcut) {
    const QString id = shortcut.brush.preset_id;   // a lista pode mudar enquanto se arrasta
    shortcut.button->setDown(false);
    auto* drag = new QDrag(this);
    drag->setMimeData(MakeBrushPresetIdMime(id));
    drag->setPixmap(shortcut.button->icon().pixmap(shortcut.button->iconSize()));
    if (drag->exec(Qt::MoveAction) == Qt::IgnoreAction) {
        panel_.GetToolStrip()->RemoveFavorite(id);   // soltou fora de qualquer alvo
    }
}

int FavoriteTools::OrderIndexAt(const QPoint& pos) const {
    const auto next = std::find_if(shortcuts_.begin(), shortcuts_.end(), [this, &pos](const Shortcut& s) {
        const QRect cell = s.button->geometry();
        const bool before = columns_ > 1 ? pos.x() < cell.center().x() : pos.y() < cell.center().y();
        return pos.y() < cell.top() || (pos.y() <= cell.bottom() && before);
    });
    if (next == shortcuts_.end()) {
        return -1;
    }
    const std::vector<ToolStripEntry>& order = panel_.GetToolStrip()->Order();
    const auto entry = std::find_if(order.begin(), order.end(), [&next](const ToolStripEntry& e) {
        return e.is_favorite && e.preset_id == next->brush.preset_id;
    });
    return entry == order.end() ? -1 : static_cast<int>(entry - order.begin());
}

bool FavoriteTools::Receive(const QString& preset_id, const QPoint& pos) {
    return panel_.GetToolStrip()->PlaceFavorite(preset_id, OrderIndexAt(pos));
}

} // namespace Draw::Zones
