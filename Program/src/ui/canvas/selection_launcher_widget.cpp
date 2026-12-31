#include "selection_launcher_widget.hpp"
#include "canvas_input_filter.hpp"
#include <QMouseEvent>
#include "../theme/live_theme.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../common/ui_text.hpp"
#include <algorithm>
#include <QApplication>
#include <QMouseEvent>

namespace Draw {

SelectionLauncherWidget::SelectionLauncherWidget(QWidget* parent)
    : QWidget(parent) {
    const auto& panel_m = Theme::Active().metrics.panel;
    setFixedHeight(panel_m.launcher_height_px);
    LiveTheme::Style(*this, []() { return ThemeProject::WorkspaceWidgetsTheme::SelectionLauncherStyle(); });

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(
        panel_m.launcher_margin_h_px,
        panel_m.launcher_margin_v_px,
        panel_m.launcher_margin_h_px,
        panel_m.launcher_margin_v_px);
    layout->setSpacing(panel_m.launcher_spacing_px);

    btn_transform_ = new QPushButton(UiText::tr("Transformar"), this);
    btn_transform_->setToolTip(UiText::tr("Transformação Livre, Rotação e Inclinação (Ctrl+T)"));
    connect(btn_transform_, &QPushButton::clicked, this, &SelectionLauncherWidget::transformRequested);

    btn_fill_ = new QPushButton(UiText::tr("Preencher"), this);
    btn_fill_->setToolTip(UiText::tr("Preencher seleção com cor ativa (Alt+Del)"));
    connect(btn_fill_, &QPushButton::clicked, this, &SelectionLauncherWidget::fillRequested);

    btn_clear_ = new QPushButton(UiText::tr("Limpar"), this);
    btn_clear_->setToolTip(UiText::tr("Apagar pixels na seleção (Del)"));
    connect(btn_clear_, &QPushButton::clicked, this, &SelectionLauncherWidget::clearRequested);

    btn_invert_ = new QPushButton(UiText::tr("Inverter"), this);
    btn_invert_->setToolTip(UiText::tr("Inverter seleção (Ctrl+Shift+I)"));
    connect(btn_invert_, &QPushButton::clicked, this, &SelectionLauncherWidget::invertRequested);

    btn_crop_ = new QPushButton(UiText::tr("Recortar"), this);
    btn_crop_->setToolTip(UiText::tr("Recortar tela pela seleção"));
    connect(btn_crop_, &QPushButton::clicked, this, &SelectionLauncherWidget::cropRequested);

    btn_desel_ = new QPushButton(UiText::tr("Desmarcar"), this);
    btn_desel_->setToolTip(UiText::tr("Desmarcar seleção (Ctrl+D)"));
    connect(btn_desel_, &QPushButton::clicked, this, &SelectionLauncherWidget::deselectRequested);

    // Controles ativos durante Transformação Livre (Ctrl+T)
    btn_confirm_ = new QPushButton(UiText::tr("Aplicar"), this);
    btn_confirm_->setToolTip(UiText::tr("Confirmar transformação (Enter)"));
    LiveTheme::Style(*btn_confirm_, []() { return ThemeProject::WorkspaceWidgetsTheme::LauncherConfirmButtonStyle(); });
    connect(btn_confirm_, &QPushButton::clicked, this, &SelectionLauncherWidget::confirmTransformRequested);

    btn_cancel_ = new QPushButton(UiText::tr("Cancelar"), this);
    btn_cancel_->setToolTip(UiText::tr("Cancelar transformação (Esc)"));
    connect(btn_cancel_, &QPushButton::clicked, this, &SelectionLauncherWidget::cancelTransformRequested);

    btn_skew_ = new QPushButton(UiText::tr("Modo: Inclinar"), this);
    btn_skew_->setToolTip(UiText::tr("Alterna modo entre Escalar/Girar e Inclinar (Skew/Shear)"));
    connect(btn_skew_, &QPushButton::clicked, this, &SelectionLauncherWidget::toggleSkewRequested);

    btn_rot_ = new QPushButton(UiText::tr("Girar 90°"), this);
    btn_rot_->setToolTip(UiText::tr("Girar 90 graus no sentido horário"));
    connect(btn_rot_, &QPushButton::clicked, this, &SelectionLauncherWidget::rotateCwRequested);

    layout->addWidget(btn_transform_);
    layout->addWidget(btn_fill_);
    layout->addWidget(btn_clear_);
    layout->addWidget(btn_invert_);
    layout->addWidget(btn_crop_);
    layout->addWidget(btn_desel_);

    layout->addWidget(btn_confirm_);
    layout->addWidget(btn_cancel_);
    layout->addWidget(btn_skew_);
    layout->addWidget(btn_rot_);

    for (QPushButton* btn : {btn_transform_, btn_fill_, btn_clear_, btn_invert_, btn_crop_, btn_desel_,
                             btn_confirm_, btn_cancel_, btn_skew_, btn_rot_}) {
        btn->installEventFilter(this);
    }

    SetTransformActive(false);
    adjustSize();
    hide();
}

void SelectionLauncherWidget::SetTransformActive(bool active, bool is_skew) {
    btn_transform_->setVisible(!active);
    btn_fill_->setVisible(!active);
    btn_clear_->setVisible(!active);
    btn_invert_->setVisible(!active);
    btn_crop_->setVisible(!active);
    btn_desel_->setVisible(!active);

    btn_confirm_->setVisible(active);
    btn_cancel_->setVisible(active);
    btn_skew_->setVisible(active);
    btn_rot_->setVisible(active);
    if (active) {
        btn_skew_->setText(is_skew ? UiText::tr("Modo: Inclinar") : UiText::tr("Modo: Escalar"));
        LiveTheme::Style(*btn_skew_, [is_skew]() { return ThemeProject::WorkspaceWidgetsTheme::LauncherSkewButtonStyle(is_skew); });
    }
    adjustSize();
}

void SelectionLauncherWidget::UpdatePosition(const QRectF& screen_sel, const QSize& parent_size) {
    adjustSize();
    int w = width();
    int h = height();

    int target_x = static_cast<int>(screen_sel.center().x() - w * 0.5);
    int target_y = static_cast<int>(screen_sel.bottom() + 8);

    target_x = std::clamp(target_x, 8, std::max(8, parent_size.width() - w - 8));
    if (target_y + h > parent_size.height() - 8) {
        target_y = static_cast<int>(screen_sel.top() - h - 8);
    }
    target_y = std::clamp(target_y, 8, std::max(8, parent_size.height() - h - 8));

    move(target_x, target_y);
    show();
    raise();
}

void SelectionLauncherWidget::HandleTabletOnButton(QPushButton* btn, QTabletEvent* event) {
    if (event->type() == QEvent::TabletPress) {
        pressed_btn_ = btn;
        btn->setDown(true);
    } else if (event->type() == QEvent::TabletMove) {
        if (pressed_btn_) {
            QPoint btn_pos = pressed_btn_->mapFromGlobal(event->globalPosition().toPoint());
            pressed_btn_->setDown(pressed_btn_->rect().contains(btn_pos));
        }
    } else if (event->type() == QEvent::TabletRelease) {
        if (pressed_btn_) {
            QPoint btn_pos = pressed_btn_->mapFromGlobal(event->globalPosition().toPoint());
            bool inside = pressed_btn_->rect().contains(btn_pos);
            pressed_btn_->setDown(false);
            if (inside) {
                pressed_btn_->animateClick();
            }
            pressed_btn_ = nullptr;
        }
    }
}

// F45: palma ou dedo (Windows Ink) e a cópia de mouse da caneta não apertam Aplicar/Cancelar.
bool SelectionLauncherWidget::IgnoresMouse(QEvent* event) const {
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease &&
        type != QEvent::MouseButtonDblClick) {
        return false;
    }
    return ShouldIgnoreMouse(*static_cast<QMouseEvent*>(event), tablet_seen_);
}

bool SelectionLauncherWidget::eventFilter(QObject* watched, QEvent* event) {
    auto* btn = qobject_cast<QPushButton*>(watched);
    if (btn) {
        if (IgnoresMouse(event)) {
            event->accept();
            return true;
        }
        if (event->type() == QEvent::TabletPress ||
            event->type() == QEvent::TabletMove ||
            event->type() == QEvent::TabletRelease) {
            auto* te = static_cast<QTabletEvent*>(event);
            tablet_seen_ = true;
            HandleTabletOnButton(btn, te);
            te->accept();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SelectionLauncherWidget::tabletEvent(QTabletEvent* event) {
    tablet_seen_ = true;
    QPoint global_pos = event->globalPosition().toPoint();
    QWidget* child = childAt(mapFromGlobal(global_pos));
    auto* btn = qobject_cast<QPushButton*>(child);
    if (btn) {
        HandleTabletOnButton(btn, event);
    }
    event->accept();
}

} // namespace Draw
