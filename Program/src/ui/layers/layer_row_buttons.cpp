// Botões da linha de camada: o olho e, no visual limpo das interfaces por zonas, o cadeado.

#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "layer_batch_actions.hpp"
#include "layer_panel_widget.hpp"
#include "layer_row_builder.hpp"
#include "layer_row_menu.hpp"
#include <QPushButton>

namespace Draw {

namespace {

constexpr QSize kCleanButtonSize(26, 32);   // alvo folgado para a caneta
constexpr int kCleanEyePx = 16;
constexpr int kLockPx = 15;
constexpr double kOpenLockAlpha = 0.45;     // aberto é o normal: presente, sem chamar atenção

QColor LockColor(bool locked) {
    const auto& colors = Theme::Active().colors;
    QColor color(locked ? colors.brand.primary_soft_text : colors.text.muted);
    color.setAlphaF(locked ? 1.0 : kOpenLockAlpha);
    return color;
}

} // namespace

QPushButton* LayerRowBuilder::MakeEyeButton(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QWidget* row_w) {
    const auto& list_m = Theme::Active().metrics.list;
    auto* btn_vis = new QPushButton(row_w);
    btn_vis->setFixedSize(list_m.layer_btn_w_px, list_m.layer_btn_h_px);
    btn_vis->setIcon(UiIcons::Eye(layer->IsVisible(), 14));
    btn_vis->setIconSize(QSize(14, 14));
    btn_vis->setToolTip(UiText::tr("Visibilidade"));
    btn_vis->setStyleSheet(ThemeProject::LayerPanelTheme::MiniIconButtonStyle(true));
    btn_vis->setContextMenuPolicy(Qt::CustomContextMenu);

    QObject::connect(btn_vis, &QPushButton::clicked, &panel, [&panel, &canvas, layer]() {
        LayerBatchActions::ApplyVisibility(panel, canvas, panel.history_, layer, !layer->IsVisible());
    });
    QObject::connect(btn_vis, &QPushButton::customContextMenuRequested, &panel,
                     [&panel, &canvas, layer, btn_vis](const QPoint& pt) {
        LayerRowMenu::ShowColorTagMenu(panel, canvas, layer, btn_vis->mapToGlobal(pt));
    });
    return btn_vis;
}

void LayerRowBuilder::BuildCleanEye(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QWidget* row_w,
                                    QHBoxLayout* hl) {
    QPushButton* eye = MakeEyeButton(panel, canvas, layer, row_w);
    eye->setFixedSize(kCleanButtonSize);
    eye->setIcon(UiIcons::Eye(layer->IsVisible(), kCleanEyePx));
    eye->setIconSize(QSize(kCleanEyePx, kCleanEyePx));
    eye->setStyleSheet(ThemeProject::LayerPanelTheme::FoldButtonStyle());
    hl->addWidget(eye);
}

void LayerRowBuilder::BuildLockButton(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QWidget* row_w,
                                      QHBoxLayout* hl) {
    const bool locked = layer->IsLocked();
    auto* button = new QPushButton(row_w);
    button->setObjectName(QStringLiteral("layerLockButton"));
    button->setFixedSize(kCleanButtonSize);
    button->setIcon(locked ? UiIcons::Lock(LockColor(locked), kLockPx) : UiIcons::LockOpen(LockColor(locked), kLockPx));
    button->setIconSize(QSize(kLockPx, kLockPx));
    button->setToolTip(locked ? UiText::tr("Destravar Camada") : UiText::tr("Travar Camada: nem pintar, nem mover"));
    button->setStyleSheet(ThemeProject::LayerPanelTheme::FoldButtonStyle());
    QObject::connect(button, &QPushButton::clicked, &panel, [&panel, &canvas, layer]() {
        LayerBatchActions::ApplyLocked(panel, canvas, panel.history_, layer, !layer->IsLocked());
    });
    hl->addWidget(button);
}

} // namespace Draw
