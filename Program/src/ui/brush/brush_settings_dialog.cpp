#include "brush_settings_dialog.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "brush_settings_percent.hpp"
#include "../tool_panels/tool_panel_sections.hpp"
#include "../theme/project/brush_settings_modal_theme.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QPainter>
#include <cmath>

namespace Draw {

using namespace BrushSettingsPercent;

BrushSettingsDialog::BrushSettingsDialog(const BrushPreset& preset, QWidget* parent)
    : QDialog(parent), preset_(preset) {
    setWindowTitle(QString("Configuração de Pincel - %1").arg(QString::fromStdString(preset.name)));
    resize(640, 520);
    ThemeProject::BrushSettingsModalTheme::Apply(this);
    SetupUI();
    UpdateTipPreview();
    // Só a prévia: reler os sliders aqui arredondaria/cortaria valores importados sem o usuário mexer.
    test_pad_->SetParams(preset_.params);
}

void BrushSettingsDialog::SetupUI() {
    const auto& modal_m = Theme::Active().metrics.modal;
    auto* main_layout = new QHBoxLayout(this);
    main_layout->setSpacing(modal_m.brush_spacing_px);

    // Coluna Esquerda: Propriedades e Formato de Ponta
    auto* left_col = new QVBoxLayout();

    // 1. Dados Básicos
    auto* basic_box = new QGroupBox("Identificação do Pincel", this);
    auto* basic_layout = new QGridLayout(basic_box);

    basic_layout->addWidget(new QLabel("Nome:", this), 0, 0);
    edit_name_ = new QLineEdit(QString::fromStdString(preset_.name), this);
    connect(edit_name_, &QLineEdit::textChanged, this, [this](const QString& txt) {
        preset_.name = txt.toStdString();
    });
    basic_layout->addWidget(edit_name_, 0, 1);

    basic_layout->addWidget(new QLabel("Modo:", this), 1, 0);
    combo_mode_ = new QComboBox(this);
    combo_mode_->addItem("Cor Normal / Caneta", static_cast<int>(BrushPaintMode::Color));
    combo_mode_->addItem("Pincel Misturador", static_cast<int>(BrushPaintMode::Brush));
    combo_mode_->addItem("Aquarela Úmida", static_cast<int>(BrushPaintMode::WaterColor));
    combo_mode_->addItem("Marcador Translúcido", static_cast<int>(BrushPaintMode::Marker));
    combo_mode_->addItem("Linha Binária", static_cast<int>(BrushPaintMode::BinaryPen));
    combo_mode_->addItem("Borracha", static_cast<int>(BrushPaintMode::Eraser));
    combo_mode_->addItem("Desfoque", static_cast<int>(BrushPaintMode::Blur));
    combo_mode_->addItem("Borrão / Smudge", static_cast<int>(BrushPaintMode::Smudge));

    int mode_idx = combo_mode_->findData(static_cast<int>(preset_.params.mode));
    if (mode_idx >= 0) {
        combo_mode_->setCurrentIndex(mode_idx);
    }
    connect(combo_mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BrushSettingsDialog::OnParamsUIChanged);
    basic_layout->addWidget(combo_mode_, 1, 1);
    left_col->addWidget(basic_box);

    // 2. Ponta do Pincel / Carimbo (Tip Image Import)
    auto* tip_box = new QGroupBox("Formato da Ponta / Carimbo", this);
    auto* tip_layout = new QVBoxLayout(tip_box);

    auto* preview_row = new QHBoxLayout();
    label_tip_preview_ = new QLabel(this);
    label_tip_preview_->setFixedSize(modal_m.tip_preview_size_px, modal_m.tip_preview_size_px);
    label_tip_preview_->setStyleSheet(ThemeProject::BrushSettingsModalTheme::TipPreviewStyle());
    label_tip_preview_->setAlignment(Qt::AlignCenter);
    preview_row->addWidget(label_tip_preview_);

    auto* tip_btn_col = new QVBoxLayout();
    label_tip_info_ = new QLabel("Ponta Circular Padrão", this);
    label_tip_info_->setStyleSheet(ThemeProject::BrushSettingsModalTheme::TipInfoLabelStyle());
    tip_btn_col->addWidget(label_tip_info_);

    auto* btn_row = new QHBoxLayout();
    auto* btn_import = new QPushButton("Importar Imagem...", this);
    btn_import->setStyleSheet(ThemeProject::BrushSettingsModalTheme::ImportButtonStyle());
    connect(btn_import, &QPushButton::clicked, this, &BrushSettingsDialog::OnImportTipClicked);
    btn_row->addWidget(btn_import);

    auto* btn_reset = new QPushButton("Padrão Circular", this);
    btn_reset->setStyleSheet(ThemeProject::BrushSettingsModalTheme::ResetTipButtonStyle());
    connect(btn_reset, &QPushButton::clicked, this, &BrushSettingsDialog::OnResetTipClicked);
    btn_row->addWidget(btn_reset);

    tip_btn_col->addLayout(btn_row);
    preview_row->addLayout(tip_btn_col);
    tip_layout->addLayout(preview_row);

    // Controles de Réplica da Ponta
    slider_spacing_ = CreateSliderRow(tip_layout, "Espaçamento:", 1, kMaxSpacingPercent, static_cast<int>(preset_.params.spacing * 100), label_spacing_val_);
    slider_angle_ = CreateSliderRow(tip_layout, "Ângulo da Ponta:", 0, 360, static_cast<int>(preset_.params.tip_angle_deg), label_angle_val_, "°");
    
    check_follow_dir_ = new QCheckBox("Seguir Direção do Traço (Dinâmico)", this);
    check_follow_dir_->setChecked(preset_.params.follow_direction);
    connect(check_follow_dir_, &QCheckBox::toggled, this, &BrushSettingsDialog::OnParamsUIChanged);
    tip_layout->addWidget(check_follow_dir_);

    slider_roundness_ = CreateSliderRow(tip_layout, "Achatamento:", 10, 100, static_cast<int>(preset_.params.roundness * 100), label_roundness_val_);
    left_col->addWidget(tip_box);

    // 3. Parâmetros de Pintura
    auto* paint_box = new QGroupBox("Dinâmica e Textura", this);
    auto* paint_layout = new QVBoxLayout(paint_box);

    slider_hardness_ = CreateSliderRow(paint_layout, "Dureza da Borda:", 0, 100, static_cast<int>(preset_.params.hardness * 100), label_hardness_val_);
    slider_density_ = CreateSliderRow(paint_layout, "Densidade / Tinta:", 1, 100, static_cast<int>(preset_.params.density * 100), label_density_val_);
    slider_blend_ = CreateSliderRow(paint_layout, "Mistura de Cor:", 0, 100, static_cast<int>(preset_.params.color_blending * 100), label_blend_val_);
    slider_dilution_ = CreateSliderRow(paint_layout, "Diluição:", 0, 100, static_cast<int>(preset_.params.dilution * 100), label_dilution_val_);
    slider_persistence_ = CreateSliderRow(paint_layout, "Persistência:", 0, 100, static_cast<int>(preset_.params.persistence * 100), label_persistence_val_);
    paint_layout->addWidget(new QLabel("Tipo de Mistura:", this));
    combo_smudge_mix_ = new QComboBox(this);
    ToolPanelSections::FillMixModes(combo_smudge_mix_);
    combo_smudge_mix_->setCurrentIndex(combo_smudge_mix_->findData(static_cast<int>(preset_.params.mix_mode)));
    connect(combo_smudge_mix_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &BrushSettingsDialog::OnParamsUIChanged);
    paint_layout->addWidget(combo_smudge_mix_);
    slider_smudge_paint_ = CreateSliderRow(paint_layout, "Tinta Própria (Borrão):", 0, kPercentScale,
                                           ToPercent(preset_.params.smudge_paint), label_smudge_paint_val_);
    slider_smudge_tip_mix_ = CreateSliderRow(paint_layout, "Mistura na Ponta (Borrão):", 0, kPercentScale,
                                             ToPercent(preset_.params.smudge_tip_mix), label_smudge_tip_mix_val_);
    slider_smudge_tip_mix_->setToolTip(
        "Quanto as cores que o borrão carrega se misturam dentro da largura do pincel.\n"
        "0 = cada cerda leva a sua cor; 100 = o pincel leva uma cor só.");
    left_col->addWidget(paint_box);

    main_layout->addLayout(left_col, 1);

    // Coluna Direita: Teste Prático (Scratchpad interativo) e Botões de Confirmação
    auto* right_col = new QVBoxLayout();
    SetupExtrasTabs(right_col);
    auto* test_box = new QGroupBox("Área de Teste do Traço (Rabisque aqui)", this);
    auto* test_layout = new QVBoxLayout(test_box);

    test_pad_ = new BrushTestPadWidget(this);
    test_layout->addWidget(test_pad_, 1);

    auto* btn_clear_test = new QPushButton("Limpar Teste", this);
    btn_clear_test->setStyleSheet(ThemeProject::BrushSettingsModalTheme::ClearTestButtonStyle());
    connect(btn_clear_test, &QPushButton::clicked, test_pad_, &BrushTestPadWidget::Clear);
    test_layout->addWidget(btn_clear_test);

    right_col->addWidget(test_box, 1);

    auto* button_box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    button_box->button(QDialogButtonBox::Ok)->setText("Salvar Pincel");
    button_box->button(QDialogButtonBox::Ok)->setStyleSheet(ThemeProject::BrushSettingsModalTheme::OkButtonStyle());
    button_box->button(QDialogButtonBox::Cancel)->setText("Cancelar");
    button_box->button(QDialogButtonBox::Cancel)->setStyleSheet(ThemeProject::BrushSettingsModalTheme::CancelButtonStyle());
    connect(button_box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(button_box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    right_col->addWidget(button_box);

    main_layout->addLayout(right_col, 1);
}

QSlider* BrushSettingsDialog::CreateSliderRow(QBoxLayout* parent, const QString& title, int min_val, int max_val, int cur_val, QLabel*& val_label, const QString& suffix) {
    auto* h_row = new QHBoxLayout();
    h_row->addWidget(new QLabel(title, this));
    val_label = new QLabel(QString::number(cur_val) + suffix, this);
    val_label->setFixedWidth(40);
    val_label->setAlignment(Qt::AlignRight);
    h_row->addWidget(val_label);

    auto* s = new QSlider(Qt::Horizontal, this);
    s->setRange(min_val, max_val);
    s->setValue(cur_val);
    connect(s, &QSlider::valueChanged, this, [this, &val_label, suffix](int val) {
        val_label->setText(QString::number(val) + suffix);
        OnParamsUIChanged();
    });

    auto* v_box = new QVBoxLayout();
    v_box->setSpacing(1);
    v_box->addLayout(h_row);
    v_box->addWidget(s);
    parent->addLayout(v_box);
    return s;
}

void BrushSettingsDialog::OnImportTipClicked() {
    QString path = QFileDialog::getOpenFileName(
        this,
        "Importar Imagem de Ponta de Pincel",
        "",
        "Imagens de Ponta (*.png *.jpg *.jpeg *.bmp);;Todos os Arquivos (*.*)"
    );
    if (path.isEmpty()) {
        return;
    }

    auto tip = BrushTipFromImageFile(path.toStdString());
    if (tip) {
        preset_.params.custom_tip = tip;
        preset_.tip_image_path = path.toStdString();
        preset_.params.tip_frames.clear();   // ponta nova: os quadros do .gih não valem mais
        preset_.tip_frame_paths.clear();
        UpdateTipPreview();
        OnParamsUIChanged();
    }
}

void BrushSettingsDialog::OnResetTipClicked() {
    preset_.params.custom_tip = nullptr;
    preset_.tip_image_path.clear();
    preset_.params.tip_frames.clear();
    preset_.tip_frame_paths.clear();
    UpdateTipPreview();
    OnParamsUIChanged();
}

void BrushSettingsDialog::UpdateTipPreview() {
    if (preset_.params.custom_tip) {
        QImage img = BrushTipToQImage(*preset_.params.custom_tip);
        QPixmap pix = QPixmap::fromImage(img.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        label_tip_preview_->setPixmap(pix);

        QFileInfo info(QString::fromStdString(preset_.tip_image_path));
        label_tip_info_->setText(QString("%1\n%2x%3 px • %4 KB")
            .arg(info.fileName().isEmpty() ? "Personalizado" : info.fileName())
            .arg(preset_.params.custom_tip->Width())
            .arg(preset_.params.custom_tip->Height())
            .arg(preset_.params.custom_tip->MemoryBytes() / 1024));
    } else {
        QPixmap pix(48, 48);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(QColor(220, 225, 235));
        p.setPen(Qt::NoPen);
        p.drawEllipse(6, 6, 36, 36);
        label_tip_preview_->setPixmap(pix);
        label_tip_info_->setText("Ponta Circular Padrão");
    }
}

void BrushSettingsDialog::OnParamsUIChanged() {
    preset_.params.mode = static_cast<BrushPaintMode>(combo_mode_->currentData().toInt());
    preset_.params.spacing = slider_spacing_->value() / 100.0;
    preset_.params.tip_angle_deg = slider_angle_->value();
    preset_.params.follow_direction = check_follow_dir_->isChecked();
    preset_.params.roundness = slider_roundness_->value() / 100.0;
    preset_.params.hardness = slider_hardness_->value() / 100.0;
    preset_.params.density = slider_density_->value() / 100.0;
    preset_.params.color_blending = slider_blend_->value() / 100.0;
    preset_.params.dilution = slider_dilution_->value() / 100.0;
    preset_.params.persistence = slider_persistence_->value() / 100.0;
    preset_.params.mix_mode = static_cast<ColorMixMode>(combo_smudge_mix_->currentData().toInt());
    preset_.params.smudge_paint = FromPercent(slider_smudge_paint_->value());
    preset_.params.smudge_tip_mix = FromPercent(slider_smudge_tip_mix_->value());
    preset_.params.scatter = FromPercent(slider_scatter_->value());
    preset_.params.dab_count = slider_dab_count_->value();
    preset_.params.size_jitter = FromPercent(slider_size_jitter_->value());
    preset_.params.opacity_jitter = FromPercent(slider_opacity_jitter_->value());
    preset_.params.rotation_jitter_deg = slider_rotation_jitter_->value();
    preset_.params.sketch = check_sketch_->isChecked();
    preset_.params.sketch_line_width = slider_sketch_width_->value();
    preset_.params.sketch_offset = FromPercent(slider_sketch_offset_->value());
    preset_.params.sketch_density = FromPercent(slider_sketch_density_->value());
    preset_.params.airbrush = check_airbrush_->isChecked();
    preset_.params.airbrush_rate = slider_airbrush_rate_->value();
    preset_.params.texture_mode = static_cast<BrushTextureMode>(combo_texture_mode_->currentData().toInt());
    preset_.params.texture_strength = FromPercent(slider_texture_strength_->value());
    preset_.params.texture_min_strength_ratio = FromPercent(slider_texture_min_->value());

    test_pad_->SetParams(preset_.params);
}

BrushPreset BrushSettingsDialog::GetPreset() const {
    BrushPreset p = preset_;
    p.name = edit_name_->text().trimmed().toStdString();
    return p;
}

} // namespace Draw
