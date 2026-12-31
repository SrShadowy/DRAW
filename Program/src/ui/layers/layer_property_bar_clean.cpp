// Visual limpo da barra de propriedades da camada, das interfaces por zonas. Os controles são os
// mesmos da barra de sempre, só que em outro lugar: quem sincroniza não precisa saber qual é.

#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "layer_property_bar.hpp"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace Draw {

namespace {

constexpr int kChipGapPx = 4;
constexpr int kArrowPx = 10;
constexpr int kPageMarginPx = 12;
constexpr int kPageGapPx = 8;
constexpr int kSliderWidthPx = 150;
constexpr int kMenuSwatchPx = 24;

QToolButton* MakeChip(const QString& text, QWidget* parent) {
    auto* chip = new QToolButton(parent);
    chip->setText(text);
    chip->setCheckable(true);
    chip->setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    LiveTheme::Style(*chip, []() { return ThemeProject::LayerPanelTheme::ChipButtonStyle(); });
    return chip;
}

} // namespace

void LayerPropertyBar::UseCleanLook() {
    if (menu_border_) {
        return;
    }
    label_opacity_name_->hide();
    slider_opacity_->setToolTip(UiText::tr("Opacidade"));
    auto* locks = new QHBoxLayout();
    locks->setSpacing(kChipGapPx);
    for (QAbstractButton** check : {&check_lock_alpha_, &check_clipping_, &check_reference_}) {
        *check = ReplaceWithChip(*check);
        locks->addWidget(*check);
    }
    connect(check_lock_alpha_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnLockAlphaBoxToggled);
    connect(check_clipping_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnClippingBoxToggled);
    connect(check_reference_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnReferenceBoxToggled);

    menu_layer_color_ = MakeEffectMenu(UiText::tr("Cor da camada"), MakeLayerColorPage());
    menu_border_ = MakeEffectMenu(UiText::tr("Contorno"), MakeBorderPage());
    auto* effects = new QHBoxLayout();
    effects->setSpacing(kChipGapPx);
    effects->addWidget(menu_layer_color_);
    effects->addWidget(menu_border_);
    auto* column = static_cast<QVBoxLayout*>(layout());
    column->addLayout(locks);
    column->addLayout(effects);
    SyncEffectMenus();
}

QAbstractButton* LayerPropertyBar::ReplaceWithChip(QAbstractButton* old) {
    QToolButton* chip = MakeChip(old->text(), this);
    chip->setToolTip(old->toolTip());
    chip->setChecked(old->isChecked());
    delete old;
    return chip;
}

// O botão fica aceso enquanto o efeito está ligado; quem liga e desliga é a chave de dentro do menu.
QToolButton* LayerPropertyBar::MakeEffectMenu(const QString& name, QWidget* content) {
    QToolButton* button = MakeChip(name, this);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setLayoutDirection(Qt::RightToLeft);   // a seta depois do nome
    button->setIconSize(QSize(kArrowPx, kArrowPx));
    button->setIcon(UiIcons::Triangle(Qt::DownArrow, kArrowPx));
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(button);
    menu->setLayoutDirection(Qt::LeftToRight);
    auto* action = new QWidgetAction(menu);
    action->setDefaultWidget(content);
    menu->addAction(action);
    button->setMenu(menu);
    connect(menu, &QMenu::aboutToHide, this, &LayerPropertyBar::SyncEffectMenus);
    // Conforme a versão do Qt, o botão alterna sozinho só depois de o menu fechar.
    connect(button, &QToolButton::clicked, this, &LayerPropertyBar::SyncEffectMenus);
    return button;
}

QWidget* LayerPropertyBar::MakeLayerColorPage() {
    auto* page = new QWidget();
    auto* grid = new QGridLayout(page);
    grid->setContentsMargins(kPageMarginPx, kPageMarginPx, kPageMarginPx, kPageMarginPx);
    grid->setSpacing(kPageGapPx);
    btn_layer_color_->setText(UiText::tr("Usar cor da camada"));
    btn_layer_color_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btn_layer_color_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    grid->addWidget(btn_layer_color_, 0, 0, 1, 2);
    grid->addWidget(new QLabel(UiText::tr("Linhas e tons escuros"), page), 1, 0);
    grid->addWidget(swatch_main_color_, 1, 1);
    grid->addWidget(new QLabel(UiText::tr("Fundo e tons claros"), page), 2, 0);
    grid->addWidget(swatch_sub_color_, 2, 1);
    for (QPushButton* swatch : {swatch_main_color_, swatch_sub_color_}) {
        swatch->setFixedSize(kMenuSwatchPx, kMenuSwatchPx);
    }
    return page;
}

QWidget* LayerPropertyBar::MakeBorderPage() {
    auto* page = new QWidget();
    auto* grid = new QGridLayout(page);
    grid->setContentsMargins(kPageMarginPx, kPageMarginPx, kPageMarginPx, kPageMarginPx);
    grid->setSpacing(kPageGapPx);
    grid->addWidget(check_border_, 0, 0);
    swatch_border_color_->setFixedSize(kMenuSwatchPx, kMenuSwatchPx);
    grid->addWidget(swatch_border_color_, 0, 1, Qt::AlignRight);
    grid->addWidget(new QLabel(UiText::tr("Tamanho"), page), 1, 0);
    grid->addWidget(slider_border_width_, 1, 1);
    grid->addWidget(new QLabel(UiText::tr("Dureza"), page), 2, 0);
    grid->addWidget(slider_border_hardness_, 2, 1);
    for (QSlider* slider : {slider_border_width_, slider_border_hardness_}) {
        slider->setMinimumWidth(kSliderWidthPx);
    }
    return page;
}

void LayerPropertyBar::SyncEffectMenus() {
    if (!menu_border_) {
        return;
    }
    menu_layer_color_->setChecked(btn_layer_color_->isChecked());
    menu_border_->setChecked(check_border_->isChecked());
}

} // namespace Draw
