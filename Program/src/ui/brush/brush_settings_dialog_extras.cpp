#include "brush_settings_dialog.hpp"
#include "brush_settings_percent.hpp"
#include "brush_texture_qt.hpp"
#include "../../brush/brush_manager.hpp"
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>

// Configurações do Pincel — abas "Variação", "Ligações" e "Textura" (F17–F19), separadas de
// brush_settings_dialog.cpp pelo teto de linhas (G5).

namespace Draw {

using namespace BrushSettingsPercent;

void BrushSettingsDialog::SetupExtrasTabs(QBoxLayout* column) {
    auto* tabs = new QTabWidget(this);
    const auto add_tab = [this, tabs](const QString& title, void (BrushSettingsDialog::*setup)(QBoxLayout*)) {
        auto* page = new QWidget(tabs);
        auto* layout = new QVBoxLayout(page);
        (this->*setup)(layout);
        layout->addStretch();
        tabs->addTab(page, title);
    };
    add_tab("Variação", &BrushSettingsDialog::SetupVariationBox);
    add_tab("Ligações", &BrushSettingsDialog::SetupSketchBox);
    add_tab("Textura", &BrushSettingsDialog::SetupTextureBox);
    column->addWidget(tabs);
}

// F17: variação sorteada por carimbo (espalhamento, spray, tamanho, opacidade, rotação).
void BrushSettingsDialog::SetupVariationBox(QBoxLayout* column) {
    auto* box = new QGroupBox("Variação do Carimbo", this);
    auto* layout = new QVBoxLayout(box);
    const BrushParams& p = preset_.params;
    slider_scatter_ = CreateSliderRow(layout, "Espalhamento:", 0, kMaxScatterDiameters * kPercentScale,
                                      ToPercent(p.scatter), label_scatter_val_);
    slider_dab_count_ = CreateSliderRow(layout, "Carimbos por Passo:", 1, kMaxDabCount, p.dab_count,
                                        label_dab_count_val_, "");
    slider_size_jitter_ = CreateSliderRow(layout, "Variação de Tamanho:", 0, kPercentScale,
                                          ToPercent(p.size_jitter), label_size_jitter_val_);
    slider_opacity_jitter_ = CreateSliderRow(layout, "Variação de Opacidade:", 0, kPercentScale,
                                             ToPercent(p.opacity_jitter), label_opacity_jitter_val_);
    slider_rotation_jitter_ = CreateSliderRow(layout, "Variação de Rotação:", 0, kMaxRotationJitterDeg,
                                              static_cast<int>(std::lround(p.rotation_jitter_deg)),
                                              label_rotation_jitter_val_, "°");
    check_airbrush_ = new QCheckBox("Airbrush (carimbar com a caneta parada)", this);
    check_airbrush_->setChecked(p.airbrush);
    connect(check_airbrush_, &QCheckBox::toggled, this, &BrushSettingsDialog::OnParamsUIChanged);
    layout->addWidget(check_airbrush_);
    slider_airbrush_rate_ = CreateSliderRow(layout, "Carimbos por Segundo:", 1, kMaxAirbrushRate,
                                            static_cast<int>(std::lround(p.airbrush_rate)),
                                            label_airbrush_rate_val_, "");
    column->addWidget(box);
}

// F18: modo Sketch — liga o ponto atual aos pontos próximos do próprio traço.
void BrushSettingsDialog::SetupSketchBox(QBoxLayout* column) {
    auto* box = new QGroupBox("Ligações (Sketch)", this);
    auto* layout = new QVBoxLayout(box);
    const BrushParams& p = preset_.params;
    check_sketch_ = new QCheckBox("Ligar aos pontos próximos do traço", this);
    check_sketch_->setChecked(p.sketch);
    connect(check_sketch_, &QCheckBox::toggled, this, &BrushSettingsDialog::OnParamsUIChanged);
    layout->addWidget(check_sketch_);
    slider_sketch_width_ = CreateSliderRow(layout, "Espessura da Linha:", 1, kMaxSketchLineWidthPx,
                                           static_cast<int>(std::lround(p.sketch_line_width)),
                                           label_sketch_width_val_, " px");
    slider_sketch_offset_ = CreateSliderRow(layout, "Recuo das Pontas:", 0, kPercentScale,
                                            ToPercent(p.sketch_offset), label_sketch_offset_val_);
    slider_sketch_density_ = CreateSliderRow(layout, "Densidade das Ligações:", 0, kPercentScale,
                                             ToPercent(p.sketch_density), label_sketch_density_val_);
    column->addWidget(box);
}

// F19: textura de padrão em coordenadas do canvas (Krita "Pattern").
void BrushSettingsDialog::SetupTextureBox(QBoxLayout* column) {
    auto* box = new QGroupBox("Textura", this);
    auto* layout = new QVBoxLayout(box);
    const BrushParams& p = preset_.params;
    auto* row = new QHBoxLayout();
    label_texture_info_ = new QLabel(this);
    row->addWidget(label_texture_info_, 1);
    auto* btn_import = new QPushButton("Importar Textura...", this);
    connect(btn_import, &QPushButton::clicked, this, &BrushSettingsDialog::OnImportTextureClicked);
    row->addWidget(btn_import);
    auto* btn_remove = new QPushButton("Remover", this);
    connect(btn_remove, &QPushButton::clicked, this, [this]() {
        preset_.params.texture = nullptr;
        preset_.texture_path.clear();
        UpdateTextureInfo();
        OnParamsUIChanged();
    });
    row->addWidget(btn_remove);
    layout->addLayout(row);
    combo_texture_mode_ = new QComboBox(this);
    combo_texture_mode_->addItem("Multiplicar", static_cast<int>(BrushTextureMode::Multiply));
    combo_texture_mode_->addItem("Subtrair", static_cast<int>(BrushTextureMode::Subtract));
    combo_texture_mode_->setCurrentIndex(combo_texture_mode_->findData(static_cast<int>(p.texture_mode)));
    connect(combo_texture_mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &BrushSettingsDialog::OnParamsUIChanged);
    layout->addWidget(combo_texture_mode_);
    slider_texture_strength_ = CreateSliderRow(layout, "Força:", 0, kPercentScale, ToPercent(p.texture_strength),
                                               label_texture_strength_val_);
    slider_texture_min_ = CreateSliderRow(layout, "Força sem Pressão:", 0, kPercentScale,
                                          ToPercent(p.texture_min_strength_ratio), label_texture_min_val_);
    column->addWidget(box);
    UpdateTextureInfo();
}

void BrushSettingsDialog::UpdateTextureInfo() {
    if (!preset_.params.texture) {
        label_texture_info_->setText("Sem textura");
        return;
    }
    label_texture_info_->setText(QString("%1×%2 px").arg(preset_.params.texture->Width())
                                     .arg(preset_.params.texture->Height()));
}

void BrushSettingsDialog::OnImportTextureClicked() {
    const QString path = QFileDialog::getOpenFileName(this, "Importar Textura", "",
                                                      "Imagens (*.png *.jpg *.jpeg *.bmp);;Todos os Arquivos (*.*)");
    if (path.isEmpty()) return;
    const QImage mask = PatternToTextureImage(QImage(path), PatternAdjust{});
    const QString dir = QDir(QString::fromStdString(BrushManager::ConfigDirectory())).filePath("textures");
    const QString target =
        QDir(dir).filePath(QString("texture_%1.png").arg(QDateTime::currentMSecsSinceEpoch()));
    if (mask.isNull()) {
        QMessageBox::warning(this, "Importar Textura", "Não foi possível ler a imagem:\n" + path);
        return;
    }
    if (!QDir().mkpath(dir) || !mask.save(target, "PNG")) {
        QMessageBox::warning(this, "Importar Textura", "Não foi possível gravar a textura em:\n" + dir);
        return;
    }
    preset_.params.texture = TextureFromFile(target);
    preset_.texture_path = target.toStdString();
    if (preset_.params.texture_strength <= 0) {
        slider_texture_strength_->setValue(kPercentScale);   // textura recém-importada começa visível
    }
    UpdateTextureInfo();
    OnParamsUIChanged();
}

} // namespace Draw
