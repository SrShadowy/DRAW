#include "layer_property_bar.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "../common/ui_text.hpp"
#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QColorDialog>
#include <QPainter>
#include <QPixmap>
#include <cmath>

namespace Draw {

static QIcon CreateLayerColorIcon(QColor main_col, QColor sub_col) {
    QPixmap pix(16, 16);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, false);
    // Quadrado de fundo (Sub cor)
    p.fillRect(5, 5, 9, 9, sub_col);
    p.setPen(QColor(60, 60, 60));
    p.drawRect(5, 5, 8, 8);
    // Quadrado da frente (Cor da camada)
    p.fillRect(1, 1, 9, 9, main_col);
    p.setPen(QColor(30, 30, 30));
    p.drawRect(1, 1, 8, 8);
    return QIcon(pix);
}

// No visual limpo a amostra mora num menu, que ficaria aberto por cima da janela de escolher a cor.
static void CloseOpenMenu() {
    if (QWidget* menu = QApplication::activePopupWidget()) {
        menu->close();
    }
}

LayerPropertyBar::LayerPropertyBar(QWidget* parent)
    : QWidget(parent) {
    SetupUI();
    LiveTheme::OnChange(*this, [this]() { UpdateColorSwatches(); });
}

void LayerPropertyBar::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(0, 0, 0, 0);
    main_layout->setSpacing(panel_m.panel_spacing_px);

    // Linha 1: Modo de Mesclagem e Opacidade
    auto* blend_row = new QHBoxLayout();
    blend_row->setSpacing(panel_m.panel_spacing_px);

    combo_blend_ = new QComboBox(this);
    combo_blend_->addItems({
        UiText::tr("Normal"),
        UiText::tr("Multiplicar"),
        UiText::tr("Tela"),
        UiText::tr("Sobreposição"),
        UiText::tr("Luminosidade (Adição)"),
        UiText::tr("Sombra"),
        UiText::tr("Cor"),
        UiText::tr("Binário (1-bit)"),
        UiText::tr("Escurecer"),
        UiText::tr("Clarear"),
        UiText::tr("Subexposição (Dodge)"),
        UiText::tr("Superexposição (Burn)"),
        UiText::tr("Luz Direta"),
        UiText::tr("Luz Suave"),
        UiText::tr("Diferença"),
        UiText::tr("Luz Linear"),
        UiText::tr("Matiz"),
        UiText::tr("Saturação"),
        UiText::tr("Luminância"),
        UiText::tr("Cor mais escura"),
        UiText::tr("Cor mais clara"),
        UiText::tr("Exclusão"),
        UiText::tr("Luz brilhante"),
        UiText::tr("Luz do pino"),
        UiText::tr("Mistura sólida"),
        UiText::tr("Subtrair"),
        UiText::tr("Dividir"),
        UiText::tr("Dissolver")
    });
    for (int mode = 0; mode < combo_blend_->count(); ++mode) {
        combo_blend_->setItemData(mode, mode);   // a posição muda quando entra "Passar através"
    }
    combo_blend_->setObjectName("comboLayerBlend");
    LiveTheme::Style(*combo_blend_, []() { return ThemeProject::LayerPanelTheme::BlendComboStyle(); });
    connect(combo_blend_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LayerPropertyBar::OnBlendIndexChanged);
    blend_row->addWidget(combo_blend_, 1);

    label_opacity_name_ = new QLabel(UiText::tr("Opac:"), this);
    LiveTheme::Style(*label_opacity_name_, []() { return ThemeProject::LayerPanelTheme::OpacityLabelStyle(); });
    blend_row->addWidget(label_opacity_name_);

    slider_opacity_ = new QSlider(Qt::Horizontal, this);
    slider_opacity_->setRange(0, 100);
    slider_opacity_->setValue(100);
    slider_opacity_->setFixedHeight(18);
    connect(slider_opacity_, &QSlider::valueChanged, this, &LayerPropertyBar::OnOpacitySliderChanged);
    blend_row->addWidget(slider_opacity_, 1);

    label_opacity_val_ = new QLabel("100%", this);
    label_opacity_val_->setFixedWidth(32);
    label_opacity_val_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    LiveTheme::Style(*label_opacity_val_, []() { return ThemeProject::LayerPanelTheme::OpacityValueStyle(); });
    blend_row->addWidget(label_opacity_val_);

    main_layout->addLayout(blend_row);

    // Linha 2: Trava de Alfa, Recorte e Efeito "Cor da Camada" (Clip Studio Paint style)
    auto* lock_row = new QHBoxLayout();
    lock_row->setSpacing(panel_m.panel_spacing_px);

    check_lock_alpha_ = new QCheckBox(UiText::tr("Travar Alfa"), this);
    check_lock_alpha_->setToolTip(UiText::tr("Bloqueia a transparência da camada"));
    LiveTheme::Style(*check_lock_alpha_, []() { return ThemeProject::LayerPanelTheme::LockAlphaCheckStyle(); });
    connect(check_lock_alpha_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnLockAlphaBoxToggled);
    lock_row->addWidget(check_lock_alpha_);

    check_clipping_ = new QCheckBox(UiText::tr("Corte"), this);
    check_clipping_->setToolTip(UiText::tr("Recorta à camada de baixo"));
    LiveTheme::Style(*check_clipping_, []() { return ThemeProject::LayerPanelTheme::ClippingCheckStyle(); });
    connect(check_clipping_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnClippingBoxToggled);
    lock_row->addWidget(check_clipping_);

    check_reference_ = new QCheckBox(UiText::tr("Referência"), this);
    check_reference_->setToolTip(UiText::tr("O balde pode detectar a área a pintar olhando só as camadas de referência"));
    LiveTheme::Style(*check_reference_, []() { return ThemeProject::LayerPanelTheme::ClippingCheckStyle(); });
    connect(check_reference_, &QAbstractButton::toggled, this, &LayerPropertyBar::OnReferenceBoxToggled);
    lock_row->addWidget(check_reference_);
    lock_row->addStretch();

    btn_layer_color_ = new QToolButton(this);
    btn_layer_color_->setCheckable(true);
    btn_layer_color_->setText(UiText::tr(" Cor"));
    btn_layer_color_->setToolTip(UiText::tr("Alterar cor da camada (Efeito Clip Studio Paint)"));
    LiveTheme::Style(*btn_layer_color_, []() { return ThemeProject::LayerPanelTheme::LayerColorToggleStyle(); });
    connect(btn_layer_color_, &QToolButton::toggled, this, &LayerPropertyBar::OnLayerColorToggled);
    lock_row->addWidget(btn_layer_color_);

    swatch_main_color_ = new QPushButton(this);
    swatch_main_color_->setFixedSize(18, 18);
    swatch_main_color_->setToolTip(UiText::tr("Cor da Camada (Tons Escuros / Linhas)"));
    swatch_main_color_->setCursor(Qt::PointingHandCursor);
    connect(swatch_main_color_, &QPushButton::clicked, this, &LayerPropertyBar::OnPickMainColor);
    lock_row->addWidget(swatch_main_color_);

    swatch_sub_color_ = new QPushButton(this);
    swatch_sub_color_->setFixedSize(18, 18);
    swatch_sub_color_->setToolTip(UiText::tr("Sub Cor (Tons Claros / Fundo)"));
    swatch_sub_color_->setCursor(Qt::PointingHandCursor);
    connect(swatch_sub_color_, &QPushButton::clicked, this, &LayerPropertyBar::OnPickSubColor);
    lock_row->addWidget(swatch_sub_color_);

    UpdateColorSwatches();
    main_layout->addLayout(lock_row);

    // Linha 3: efeito de contorno da pasta. Aplica ao grupo inteiro, sem tocar nos pixels.
    auto* border_row = new QHBoxLayout();
    border_row->setSpacing(panel_m.panel_spacing_px);
    check_border_ = new QCheckBox(UiText::tr("Contorno"), this);
    check_border_->setToolTip(UiText::tr("Contorno ao redor do que a camada desenha; numa pasta, do conjunto (efeito vivo)"));
    connect(check_border_, &QCheckBox::toggled, this, &LayerPropertyBar::OnBorderToggled);
    border_row->addWidget(check_border_);

    swatch_border_color_ = new QPushButton(this);
    swatch_border_color_->setFixedSize(18, 18);
    swatch_border_color_->setToolTip(UiText::tr("Cor da borda"));
    swatch_border_color_->setCursor(Qt::PointingHandCursor);
    connect(swatch_border_color_, &QPushButton::clicked, this, &LayerPropertyBar::OnPickBorderColor);
    border_row->addWidget(swatch_border_color_);

    slider_border_width_ = new QSlider(Qt::Horizontal, this);
    slider_border_width_->setRange(static_cast<int>(std::ceil(kMinBorderWidthPx)),
                                   static_cast<int>(std::ceil(kMaxBorderWidthPx)));
    slider_border_width_->setToolTip(UiText::tr("Largura da borda (px)"));
    connect(slider_border_width_, &QSlider::valueChanged, this, &LayerPropertyBar::OnBorderWidthChanged);
    border_row->addWidget(slider_border_width_, 1);

    slider_border_hardness_ = new QSlider(Qt::Horizontal, this);
    slider_border_hardness_->setRange(0, 100);
    slider_border_hardness_->setToolTip(UiText::tr("Dureza: 100 = contorno duro; 0 = borda suave"));
    connect(slider_border_hardness_, &QSlider::valueChanged, this, &LayerPropertyBar::OnBorderHardnessChanged);
    border_row->addWidget(slider_border_hardness_, 1);
    main_layout->addLayout(border_row);
}

void LayerPropertyBar::UpdateColorSwatches() {
    QColor c1(cur_main_color_.r, cur_main_color_.g, cur_main_color_.b);
    QColor c2(cur_sub_color_.r, cur_sub_color_.g, cur_sub_color_.b);

    if (btn_layer_color_) {
        btn_layer_color_->setIcon(CreateLayerColorIcon(c1, c2));
    }
    if (swatch_main_color_) {
        swatch_main_color_->setStyleSheet(ThemeProject::LayerPanelTheme::ColorSwatchStyle(c1));
        swatch_main_color_->setEnabled(btn_layer_color_ && btn_layer_color_->isChecked());
    }
    if (swatch_sub_color_) {
        swatch_sub_color_->setStyleSheet(ThemeProject::LayerPanelTheme::ColorSwatchStyle(c2));
        swatch_sub_color_->setEnabled(btn_layer_color_ && btn_layer_color_->isChecked());
    }
}

// Pasta comum mostra "Passar através"; escolher um modo (Normal também) isola a pasta.
void LayerPropertyBar::SyncBlendCombo(const Layer& active) {
    const QSignalBlocker block(combo_blend_);
    const bool is_folder = active.Type() == LayerType::Folder;
    const int pass_through_at = combo_blend_->findData(kPassThroughFolder);
    if (is_folder && pass_through_at < 0) {
        combo_blend_->insertItem(0, UiText::tr("Passar através"), kPassThroughFolder);
    } else if (!is_folder && pass_through_at >= 0) {
        combo_blend_->removeItem(pass_through_at);
    }
    combo_blend_->setToolTip(is_folder ? UiText::tr("Passar através: as camadas da pasta misturam direto com o que está embaixo.\n"
                                         "Qualquer outro modo compõe a pasta sozinha e mistura o resultado.")
                                       : QString());
    const bool passes_through = is_folder && !active.IsolatesContent();
    combo_blend_->setCurrentIndex(
        combo_blend_->findData(passes_through ? kPassThroughFolder : static_cast<int>(active.Mode())));
}

void LayerPropertyBar::SyncActiveLayer(const Layer* active) {
    if (!active) {
        setEnabled(false);
        return;
    }
    setEnabled(true);

    slider_opacity_->blockSignals(true);
    slider_opacity_->setValue(static_cast<int>(active->Opacity() * 100));
    slider_opacity_->blockSignals(false);

    label_opacity_val_->setText(QString("%1%").arg(static_cast<int>(active->Opacity() * 100)));

    SyncBlendCombo(*active);

    check_clipping_->blockSignals(true);
    check_clipping_->setChecked(active->IsClippingGroup());
    check_clipping_->blockSignals(false);

    check_lock_alpha_->blockSignals(true);
    check_lock_alpha_->setChecked(active->IsLockTransparency());
    check_lock_alpha_->blockSignals(false);

    check_reference_->blockSignals(true);
    check_reference_->setChecked(active->IsReference());
    check_reference_->blockSignals(false);

    btn_layer_color_->blockSignals(true);
    btn_layer_color_->setChecked(active->HasLayerColor());
    btn_layer_color_->blockSignals(false);

    cur_main_color_ = active->LayerColor();
    cur_sub_color_ = active->SubColor();
    UpdateColorSwatches();

    // Camada ou pasta. Valores lidos do efeito (ou do padrão).
    const bool can_outline = active != nullptr;   // qualquer camada aceita o contorno
    const BorderEffect& border = active ? active->Border() : BorderEffect{};
    cur_border_color_ = border.Color();
    if (check_border_) {
        const QSignalBlocker block(check_border_);
        check_border_->setEnabled(can_outline);
        check_border_->setChecked(border.Enabled());
    }
    if (slider_border_width_) {
        const QSignalBlocker block(slider_border_width_);
        slider_border_width_->setEnabled(can_outline);
        slider_border_width_->setValue(static_cast<int>(std::lround(border.WidthPx())));
    }
    if (slider_border_hardness_) {
        const QSignalBlocker block(slider_border_hardness_);
        slider_border_hardness_->setEnabled(can_outline);
        slider_border_hardness_->setValue(static_cast<int>(std::lround(border.Hardness() * 100)));
    }
    if (swatch_border_color_) {
        swatch_border_color_->setEnabled(can_outline);
        swatch_border_color_->setStyleSheet(
            QStringLiteral("background-color: rgb(%1,%2,%3);")
                .arg(cur_border_color_.r).arg(cur_border_color_.g).arg(cur_border_color_.b));
    }
    SyncEffectMenus();
}

void LayerPropertyBar::OnBlendIndexChanged(int index) {
    emit blendModeChanged(combo_blend_->itemData(index).toInt());
}

void LayerPropertyBar::OnOpacitySliderChanged(int value) {
    label_opacity_val_->setText(QString("%1%").arg(value));
    emit opacityChanged(value);
}

void LayerPropertyBar::OnLockAlphaBoxToggled(bool checked) {
    emit lockAlphaToggled(checked);
}

void LayerPropertyBar::OnClippingBoxToggled(bool checked) {
    emit clippingToggled(checked);
}

void LayerPropertyBar::OnReferenceBoxToggled(bool checked) {
    emit referenceToggled(checked);
}

void LayerPropertyBar::OnLayerColorToggled(bool checked) {
    UpdateColorSwatches();
    SyncEffectMenus();
    emit layerColorToggled(checked);
}

void LayerPropertyBar::OnPickMainColor() {
    CloseOpenMenu();
    QColor cur(cur_main_color_.r, cur_main_color_.g, cur_main_color_.b);
    QColor chosen = QColorDialog::getColor(cur, this, UiText::tr("Cor da Camada (Tons Escuros / Linhas)"));
    if (chosen.isValid()) {
        cur_main_color_ = Color32(chosen.red(), chosen.green(), chosen.blue(), 255);
        UpdateColorSwatches();
        emit layerColorChanged(cur_main_color_, cur_sub_color_);
    }
}

void LayerPropertyBar::OnPickSubColor() {
    CloseOpenMenu();
    QColor cur(cur_sub_color_.r, cur_sub_color_.g, cur_sub_color_.b);
    QColor chosen = QColorDialog::getColor(cur, this, UiText::tr("Sub Cor (Tons Claros / Fundo)"));
    if (chosen.isValid()) {
        cur_sub_color_ = Color32(chosen.red(), chosen.green(), chosen.blue(), 255);
        UpdateColorSwatches();
        emit layerColorChanged(cur_main_color_, cur_sub_color_);
    }
}

void LayerPropertyBar::OnBorderToggled(bool checked) {
    SyncEffectMenus();
    emit borderToggled(checked);
}

void LayerPropertyBar::OnPickBorderColor() {
    CloseOpenMenu();
    const QColor cur(cur_border_color_.r, cur_border_color_.g, cur_border_color_.b, cur_border_color_.a);
    const QColor chosen = QColorDialog::getColor(cur, this, UiText::tr("Cor do Contorno do Grupo"),
                                                 QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid()) {
        return;
    }
    cur_border_color_ = Color32(static_cast<uint8_t>(chosen.red()),
                                static_cast<uint8_t>(chosen.green()),
                                static_cast<uint8_t>(chosen.blue()),
                                static_cast<uint8_t>(chosen.alpha()));
    swatch_border_color_->setStyleSheet(
        QStringLiteral("background-color: rgb(%1,%2,%3);")
            .arg(cur_border_color_.r).arg(cur_border_color_.g).arg(cur_border_color_.b));
    emit borderColorChanged(cur_border_color_);
}

void LayerPropertyBar::OnBorderWidthChanged(int value) {
    emit borderWidthChanged(value);
}

void LayerPropertyBar::OnBorderHardnessChanged(int value) {
    emit borderHardnessChanged(value);
}

} // namespace Draw
