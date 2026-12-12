#include "new_canvas_dialog.hpp"
#include "../theme/project/new_canvas_modal_theme.hpp"
#include "../common/ui_icons.hpp"
#include "ui_new_canvas_dialog.h"
#include <QColorDialog>
#include <QDialogButtonBox>

namespace Draw {

struct PresetDef {
    const char* name;
    int w;
    int h;
    int dpi;
};

static const PresetDef kPresets[] = {
    {"Personalizado", 0, 0, 0},
    {"Full HD (1920 × 1080, 300 DPI)", 1920, 1080, 300},
    {"4K UHD (3840 × 2160, 300 DPI)", 3840, 2160, 300},
    {"A4 Ilustração (2480 × 3508, 300 DPI)", 2480, 3508, 300},
    {"A5 Ilustração (1748 × 2480, 300 DPI)", 1748, 2480, 300},
    {"B5 Mangá Oficial (2079 × 2953, 300 DPI)", 2079, 2953, 300},
    {"Quadrado HD (2048 × 2048, 300 DPI)", 2048, 2048, 300},
    {"Web Banner (1500 × 500, 72 DPI)", 1500, 500, 72},
    {"Avatar / Ícone (512 × 512, 72 DPI)", 512, 512, 72}
};

NewCanvasDialog::NewCanvasDialog(QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::NewCanvasDialog>()) {
    SetupUI();
}

NewCanvasDialog::~NewCanvasDialog() = default;

void NewCanvasDialog::SetupUI() {
    // O layout (título, tamanho fixo, campos, faixas e fundos) vive em new_canvas_dialog.ui. Aqui ficam
    // o tema, o ícone, a lista de predefinições (tabela kPresets) e as ligações.
    ui_->setupUi(this);
    ui_->mainLayout->setSpacing(Theme::Active().metrics.modal.log_spacing_px);

    combo_presets_ = ui_->comboPresets;
    for (const auto& p : kPresets) {
        combo_presets_->addItem(p.name);
    }
    combo_presets_->setCurrentIndex(1); // Default Full HD
    connect(combo_presets_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &NewCanvasDialog::OnPresetChanged);

    spin_width_ = ui_->spinWidth;
    spin_height_ = ui_->spinHeight;
    spin_dpi_ = ui_->spinDpi;
    ui_->labelAnchor->setVisible(false);
    ui_->comboAnchor->setVisible(false);
    ui_->btnSwap->setIcon(UiIcons::Swap());
    connect(ui_->btnSwap, &QPushButton::clicked, this, &NewCanvasDialog::OnSwapDimensions);

    combo_bg_ = ui_->comboBackground;
    connect(combo_bg_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &NewCanvasDialog::OnBgColorChanged);
    btn_pick_color_ = ui_->btnPickColor;
    btn_pick_color_->setStyleSheet(ThemeProject::NewCanvasModalTheme::ColorSwatchButtonStyle(Qt::white));
    btn_pick_color_->setVisible(false);
    connect(btn_pick_color_, &QPushButton::clicked, this, &NewCanvasDialog::OnPickCustomColor);

    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void NewCanvasDialog::OnPresetChanged(int index) {
    if (index > 0 && index < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]))) {
        spin_width_->setValue(kPresets[index].w);
        spin_height_->setValue(kPresets[index].h);
        spin_dpi_->setValue(kPresets[index].dpi);
    }
}

void NewCanvasDialog::OnSwapDimensions() {
    int w = spin_width_->value();
    int h = spin_height_->value();
    spin_width_->setValue(h);
    spin_height_->setValue(w);
}

void NewCanvasDialog::OnBgColorChanged(int index) {
    btn_pick_color_->setVisible(index == 2);
}

void NewCanvasDialog::OnPickCustomColor() {
    QColor c = QColorDialog::getColor(custom_bg_color_, this, "Escolher Cor de Fundo");
    if (c.isValid()) {
        custom_bg_color_ = c;
        btn_pick_color_->setStyleSheet(ThemeProject::NewCanvasModalTheme::ColorSwatchButtonStyle(c));
    }
}

void NewCanvasDialog::ConfigureForResize(int width, int height, double dpi) {
    setWindowTitle("Tamanho do Canvas");
    combo_presets_->setCurrentIndex(0);   // Personalizado

    // O diálogo novo limita a 16 px para evitar canvas inútil; redimensionar aceita o mesmo
    // contrato do motor (1..100000) para não encolher abaixo do que o arquivo permite.
    spin_width_->setRange(kMinCanvasDimensionPx, kMaxCanvasDimensionPx);
    spin_height_->setRange(kMinCanvasDimensionPx, kMaxCanvasDimensionPx);
    spin_dpi_->setRange(kMinCanvasDpi, kMaxCanvasDpi);
    spin_width_->setValue(width);
    spin_height_->setValue(height);
    spin_dpi_->setValue(static_cast<int>(dpi));

    ui_->labelAnchor->setVisible(true);
    ui_->comboAnchor->setVisible(true);
    ui_->groupBackground->setVisible(false);
    if (auto* ok = ui_->buttonBox->button(QDialogButtonBox::Ok)) {
        ok->setText("Aplicar");
    }
}

int NewCanvasDialog::CanvasWidth() const noexcept {
    return spin_width_->value();
}

int NewCanvasDialog::CanvasHeight() const noexcept {
    return spin_height_->value();
}

double NewCanvasDialog::CanvasDpi() const noexcept {
    return static_cast<double>(spin_dpi_->value());
}

CanvasAnchor NewCanvasDialog::SelectedAnchor() const noexcept {
    return (ui_->comboAnchor->currentIndex() == 1) ? CanvasAnchor::Center : CanvasAnchor::TopLeft;
}

QColor NewCanvasDialog::BackgroundColor() const noexcept {
    int idx = combo_bg_->currentIndex();
    if (idx == 0) {
        return Qt::white;
    }
    if (idx == 1) {
        return Qt::transparent;
    }
    return custom_bg_color_;
}

} // namespace Draw
