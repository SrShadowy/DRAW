// O que abre e fecha: bordas, gavetas e painéis que saltam de um botão.
#include "live_shell.hpp"

#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "../theme/theme.hpp"
#include "float_frame.hpp"
#include "panel_box.hpp"
#include "piece_bank.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kAwayPx = 60;            // folga além da zona antes de ela fechar
constexpr int kHandleLongPx = 110;
constexpr int kHandleThinPx = 8;
constexpr int kHandleInsetPx = 3;
constexpr int kPanelMinWidthPx = 260;
constexpr int kPanelMinHeightPx = 200;
constexpr int kPanelMaxWidthPx = 380;
constexpr int kPanelPaddingPx = 8;
constexpr int kPanelGapPx = 6;

int GapTo(const QRect& area, const QPoint& pos) {
    const int dx = std::max({area.left() - pos.x(), 0, pos.x() - area.right()});
    const int dy = std::max({area.top() - pos.y(), 0, pos.y() - area.bottom()});
    return std::max(dx, dy);
}

} // namespace

QRect LiveShell::BesideRulers() const {
    const QWidget* canvas = bank_.CanvasSlot();
    return canvas && canvas->layout() ? center_.marginsRemoved(canvas->layout()->contentsMargins()) : center_;
}

void LiveShell::FollowRulers() {
    if (BesideRulers() != beside_rulers_) {
        Relayout();
    }
}

bool LiveShell::IsOnRuler(const QWidget& target, const QPoint& pos) const {
    const QWidget* canvas = bank_.CanvasSlot();
    return canvas && canvas->isAncestorOf(&target) && center_.contains(pos) && !beside_rulers_.contains(pos);
}

int LiveShell::DistanceToEdge(ZoneId id, const QPoint& pos) const {
    if (id == ZoneId::Bottom || id == ZoneId::Float) {
        return beside_rulers_.bottom() - pos.y();
    }
    if (IsHorizontal(id)) {
        return pos.y() - beside_rulers_.top();
    }
    return IsLeftSide(id) ? pos.x() - beside_rulers_.left() : beside_rulers_.right() - pos.x();
}

void LiveShell::UpdateHandles() {
    const QString color = Theme::Active().colors.text.muted;
    for (const ZoneId id : kAllZones) {
        const auto index = static_cast<size_t>(id);
        QToolButton* handle = handles_[index];
        const bool shown = spec_.At(id).on && Hides(id) && !open_[index] && !painting_hidden_;
        handle->setVisible(shown);
        if (!shown) {
            continue;
        }
        const QRect& zone = targets_[index];
        if (IsHorizontal(id)) {
            const bool bottom = id == ZoneId::Bottom || id == ZoneId::Float;
            const int y = bottom ? beside_rulers_.bottom() - kHandleThinPx - kHandleInsetPx : beside_rulers_.top() + kHandleInsetPx;
            handle->setGeometry(zone.center().x() - kHandleLongPx / 2, y, kHandleLongPx, kHandleThinPx);
        } else {
            const int x = IsLeftSide(id) ? beside_rulers_.left() + kHandleInsetPx
                                         : beside_rulers_.right() - kHandleThinPx - kHandleInsetPx;
            handle->setGeometry(x, zone.center().y() - kHandleLongPx / 2, kHandleThinPx, kHandleLongPx);
        }
        handle->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: none; border-radius: %2px; }")
                                  .arg(color).arg(kHandleThinPx / 2));
        handle->raise();
    }
}

void LiveShell::PointerAt(const QPoint& pos, bool pressed) {
    pointer_ = pos;
    if (editing_ || pressed || popup_ || !center_.contains(pos)) {
        return;
    }
    for (const ZoneId id : kAllZones) {
        const bool closed = spec_.At(id).on && Hides(id) && !IsOpen(id);
        const int distance = DistanceToEdge(id, pos);
        if (closed && distance < spec_.edge_px) {   // negativa: em cima da régua, antes da borda
            SetOpen(id, true);
        }
    }
}

void LiveShell::SetOpen(ZoneId id, bool open) {
    const auto index = static_cast<size_t>(id);
    if (open_[index] == open) {
        return;
    }
    open_[index] = open;
    if (open) {
        // Nasce fora da tela para o deslize ter de onde vir.
        if (!frames_[index]->isVisible()) {
            frames_[index]->setGeometry(HiddenRect(id));
        }
        frames_[index]->raise();
        away_timer_.start();
    }
    ApplyGeometry(true);
}

void LiveShell::CloseAll() {
    for (const ZoneId id : kAllZones) {
        SetOpen(id, false);
    }
}

void LiveShell::CloseIfAway() {
    bool any_open = false;
    for (const ZoneId id : kAllZones) {
        if (!IsOpen(id)) {
            continue;
        }
        const bool holds_panel = popup_ && popup_zone_ == id;
        const bool using_it = QApplication::mouseButtons() != Qt::NoButton || QApplication::activePopupWidget();
        // Entre a borda da tela e a zona também conta como perto: é o caminho até ela.
        QRect near_area = ZoneRect(id);
        near_area = near_area.united(HiddenRect(id).intersected(rect().adjusted(-1, -1, 1, 1)));
        if (!holds_panel && !using_it && GapTo(near_area, pointer_) > kAwayPx) {
            SetOpen(id, false);
        } else {
            any_open = true;
        }
    }
    if (!any_open) {
        away_timer_.stop();
    }
}

// Pedido pelo menu Painéis da janela.
void LiveShell::OpenAskedPanel(const QString& id) {
    if (bank_.LeavesColorPanel(id)) {
        // A janela pôs o painel de volta como aba da Cor ao fechar o encaixe: refaz ou solta.
        if (spec_.Shows(id)) {
            Rebuild();
        } else {
            FloatFromButton(id);
        }
        return;
    }
    const int loose = spec_.IndexOfFloatingWith(id);
    if (loose >= 0) {
        floats_[static_cast<size_t>(loose)]->show();
        floats_[static_cast<size_t>(loose)]->raise();
        floats_[static_cast<size_t>(loose)]->activateWindow();
        return;
    }
    if (!spec_.Shows(id) && spec_.homes.contains(id)) {
        ReopenPanel(id);
    }
    const int index = spec_.IndexOfZoneWith(id);
    if (index < 0 || !spec_.zones[static_cast<size_t>(index)].on) {
        ShowPanel({id}, nullptr);   // fora da interface: abre no meio
        return;
    }
    const auto zone = static_cast<ZoneId>(index);
    if (Hides(zone)) {
        SetOpen(zone, true);
    }
    for (const ZoneFrame::ShownPiece& piece : Frame(zone).Pieces()) {
        if (piece.id == id && piece.as_button && !popup_) {
            popup_zone_ = zone;
            ShowPanel({id}, piece.widget);
        }
    }
}

void LiveShell::ShowPanel(const QStringList& ids, QWidget* anchor) {
    const bool same = popup_ && popup_ids_ == ids;
    ClosePanel();
    if (same) {
        return;   // segundo clique no mesmo botão
    }
    popup_ids_ = ids;
    auto* panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("zonePanel"));
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setAutoFillBackground(true);
    auto* column = new QVBoxLayout(panel);
    column->setContentsMargins(kPanelPaddingPx, kPanelPaddingPx, kPanelPaddingPx, kPanelPaddingPx);
    column->setSpacing(kPanelGapPx);
    for (const QString& id : ids) {
        const PieceInfo* info = FindPiece(id);
        QWidget* widget = bank_.Take(id);
        if (!info || !widget) {
            continue;
        }
        if (info->shape == PieceShape::Panel) {
            auto* box = new PanelBox(panel);
            connect(box, &PanelBox::gripMade, this, &LiveShell::WatchPanel);
            connect(box, &PanelBox::floatRequested, this, &LiveShell::FloatFromButton);
            connect(box, &PanelBox::closeRequested, this, &LiveShell::ClosePanel, Qt::QueuedConnection);
            connect(box, &PanelBox::menuRequested, this, &LiveShell::OfferPanelMenu);
            box->AddPanel(id, widget);
            column->addWidget(box, 1);
            continue;
        }
        column->addWidget(widget);
        widget->show();
    }
    popup_ = panel;
    const bool has_panel = std::any_of(ids.begin(), ids.end(), [](const QString& id) {
        const PieceInfo* info = FindPiece(id);
        return info && info->shape == PieceShape::Panel;
    });
    QSize wanted = panel->sizeHint();
    if (has_panel) {
        wanted = wanted.expandedTo(QSize(kPanelMinWidthPx, kPanelMinHeightPx));
        wanted.setWidth(std::max(panel->minimumSizeHint().width(), std::min(wanted.width(), kPanelMaxWidthPx)));
    }
    panel->setGeometry(PanelRect(wanted, anchor));
    panel->show();
    panel->raise();
}

QRect LiveShell::PanelRect(const QSize& wanted, QWidget* anchor) const {
    const QRect room = rect().adjusted(kPanelGapPx, kPanelGapPx, -kPanelGapPx, -kPanelGapPx);
    const QSize size = wanted.boundedTo(room.size());
    QPoint at = center_.center() - QPoint(size.width() / 2, size.height() / 2);
    if (anchor) {
        const QRect button(anchor->mapTo(this, QPoint(0, 0)), anchor->size());
        const QRect zone = ZoneRect(popup_zone_);
        if (!IsHorizontal(popup_zone_)) {
            const int side = IsLeftSide(popup_zone_) ? zone.right() + kPanelGapPx
                                                     : zone.left() - kPanelGapPx - size.width();
            at = QPoint(side, button.top());
        } else if (popup_zone_ == ZoneId::Bottom || popup_zone_ == ZoneId::Float) {
            at = QPoint(button.center().x() - size.width() / 2, zone.top() - kPanelGapPx - size.height());
        } else {
            at = QPoint(button.center().x() - size.width() / 2, zone.bottom() + kPanelGapPx);
        }
    }
    at.setX(std::clamp(at.x(), room.left(), room.right() - size.width() + 1));
    at.setY(std::clamp(at.y(), room.top(), room.bottom() - size.height() + 1));
    return {at, size};
}

void LiveShell::ClosePanel() {
    if (!popup_) {
        return;
    }
    QFrame* panel = popup_;
    popup_ = nullptr;
    const QStringList ids = std::exchange(popup_ids_, {});
    for (const QString& id : ids) {
        QWidget* widget = bank_.Take(id);
        if (widget && panel->isAncestorOf(widget)) {
            bank_.Park(widget);
        }
    }
    panel->hide();
    panel->deleteLater();
    // Peças que estavam no "»" voltam para a barra delas (escondidas, até caberem).
    const ZoneSpec& zone = spec_.At(popup_zone_);
    const bool from_overflow = std::any_of(ids.begin(), ids.end(), [&](const QString& id) {
        return zone.pieces.contains(id) && frames_[static_cast<size_t>(popup_zone_)]->OverflowPieces().contains(id);
    });
    if (from_overflow) {
        frames_[static_cast<size_t>(popup_zone_)]->SetContents(spec_);
        frames_[static_cast<size_t>(popup_zone_)]->FitContents();
    }
    away_timer_.start();
}

void LiveShell::SetPaintingHidden(bool hidden) {
    if (painting_hidden_ == hidden) {
        return;
    }
    painting_hidden_ = hidden;
    ApplyGeometry(true);
}

void LiveShell::HandlePointer(QObject* watched, QEvent* event) {
    auto* target = qobject_cast<QWidget*>(watched);
    if (!target || target->window() != window_.window()) {
        return;
    }
    const auto* pointer = static_cast<QSinglePointEvent*>(event);
    const QPoint pos = mapFromGlobal(pointer->globalPosition().toPoint());
    const bool press = event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TabletPress;
    const bool release = event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::TabletRelease;
    if (press && popup_ && !popup_->geometry().contains(pos)) {
        const QWidget* zone = frames_[static_cast<size_t>(popup_zone_)];
        // O próprio botão fecha o painel pelo clique; fora da zona, qualquer toque fecha.
        if (!zone->geometry().contains(pos)) {
            ClosePanel();
        }
    }
    if (press) {
        BringFloatForward(*target);
        if (IsOnRuler(*target, pos)) {
            CloseAll();   // vai puxar uma guia: precisa ver o desenho inteiro
        }
    }
    const QWidget* canvas = window_.GetCanvasWidget();
    if (spec_.hide_while_painting && !editing_ && target == canvas && (press || release)) {
        SetPaintingHidden(press && pointer->button() == Qt::LeftButton);
    }
    PointerAt(pos, press || pointer->buttons() != Qt::NoButton);
}

bool LiveShell::eventFilter(QObject* watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::TabletMove:
    case QEvent::TabletPress:
    case QEvent::TabletRelease:
        HandlePointer(watched, event);
        break;
    case QEvent::LayoutRequest:
        if (watched == bank_.CanvasSlot()) {
            FollowRulers();
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace Draw::Zones
