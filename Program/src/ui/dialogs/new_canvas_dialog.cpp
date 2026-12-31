#include "new_canvas_dialog.hpp"
#include "margin_models.hpp"
#include "../theme/project/new_canvas_modal_theme.hpp"
#include "../theme/live_theme.hpp"
#include "../common/ui_icons.hpp"
#include "ui_new_canvas_dialog.h"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QLocale>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>
#include <optional>

namespace Draw {

struct PresetDef {
    const char* name;
    int w;
    int h;
    int dpi;
    std::optional<MarginModels::BuiltIn> margins{};   // o modelo que vem junto (F41i)
};

namespace {

constexpr double kCentimetersPerInch = 2.54;
constexpr int kFieldWidthPx = 160;

[[nodiscard]] int Proportional(int value, int numerator, int denominator) {
    return static_cast<int>(std::lround(static_cast<double>(value) * numerator / denominator));
}

} // namespace

static const PresetDef kPresets[] = {
    {DRAW_UI_TEXT("Draw::UiText", "Personalizado"), 0, 0, 0},
    {DRAW_UI_TEXT("Draw::UiText", "Full HD (1920 × 1080, 300 DPI)"), 1920, 1080, 300},
    {DRAW_UI_TEXT("Draw::UiText", "4K UHD (3840 × 2160, 300 DPI)"), 3840, 2160, 300},
    {DRAW_UI_TEXT("Draw::UiText", "A4 Ilustração (2480 × 3508, 300 DPI)"), 2480, 3508, 300},
    {DRAW_UI_TEXT("Draw::UiText", "A5 Ilustração (1748 × 2480, 300 DPI)"), 1748, 2480, 300},
    {DRAW_UI_TEXT("Draw::UiText", "B5 Mangá Oficial (2079 × 2953, 300 DPI)"), 2079, 2953, 300},
    // O corte mais a sangria de cada lado: 188 × 263 mm e 230 × 320 mm.
    {DRAW_UI_TEXT("Draw::UiText", "Mangá B5 com sangria (2220 × 3106, 300 DPI)"), 2220, 3106, 300,
     MarginModels::BuiltIn::MangaB5},
    {DRAW_UI_TEXT("Draw::UiText", "Mangá B4 com sangria (2717 × 3780, 300 DPI)"), 2717, 3780, 300,
     MarginModels::BuiltIn::MangaB4},
    {DRAW_UI_TEXT("Draw::UiText", "Quadrado HD (2048 × 2048, 300 DPI)"), 2048, 2048, 300},
    {DRAW_UI_TEXT("Draw::UiText", "Web Banner (1500 × 500, 72 DPI)"), 1500, 500, 72},
    {DRAW_UI_TEXT("Draw::UiText", "Avatar / Ícone (512 × 512, 72 DPI)"), 512, 512, 72}
};

NewCanvasDialog::NewCanvasDialog(QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::NewCanvasDialog>()) {
    SetupUI();
}

NewCanvasDialog::~NewCanvasDialog() = default;

void NewCanvasDialog::SetupUI() {
    // O layout (título, campos, faixas e fundos) vive em new_canvas_dialog.ui. Aqui ficam
    // o tema, o ícone, a lista de predefinições (tabela kPresets) e as ligações.
    ui_->setupUi(this);
    ui_->gridDimensions->setColumnMinimumWidth(1, kFieldWidthPx);

    combo_presets_ = ui_->comboPresets;
    for (const auto& p : kPresets) {
        combo_presets_->addItem(UiText::tr(p.name));
    }
    combo_presets_->setCurrentIndex(1); // Default Full HD
    connect(combo_presets_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &NewCanvasDialog::OnPresetChanged);

    spin_width_ = ui_->spinWidth;
    spin_height_ = ui_->spinHeight;
    spin_dpi_ = ui_->spinDpi;
    ui_->labelAnchor->setVisible(false);
    ui_->comboAnchor->setVisible(false);
    ui_->checkLockRatio->setVisible(false);
    ui_->groupPreview->setVisible(false);
    connect(spin_width_, &QSpinBox::valueChanged, this, &NewCanvasDialog::OnWidthChanged);
    connect(spin_height_, &QSpinBox::valueChanged, this, &NewCanvasDialog::OnHeightChanged);
    connect(ui_->checkLockRatio, &QCheckBox::toggled, this, &NewCanvasDialog::OnLockRatioToggled);
    connect(ui_->comboAnchor, &QComboBox::currentIndexChanged, this, &NewCanvasDialog::UpdatePreview);
    ui_->btnSwap->setIcon(UiIcons::Swap());
    connect(ui_->btnSwap, &QPushButton::clicked, this, &NewCanvasDialog::OnSwapDimensions);

    combo_bg_ = ui_->comboBackground;
    connect(combo_bg_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &NewCanvasDialog::OnBgColorChanged);
    SetMarginTemplates({});
    connect(ui_->comboMargins, &QComboBox::currentIndexChanged, this, &NewCanvasDialog::UpdatePreview);
    connect(spin_dpi_, &QSpinBox::valueChanged, this, &NewCanvasDialog::UpdatePreview);
    btn_pick_color_ = ui_->btnPickColor;
    btn_pick_color_->setStyleSheet(ThemeProject::NewCanvasModalTheme::ColorSwatchButtonStyle(Qt::white));
    btn_pick_color_->setVisible(false);
    connect(btn_pick_color_, &QPushButton::clicked, this, &NewCanvasDialog::OnPickCustomColor);

    SetupButtons(UiText::tr("Criar"));
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    UpdatePreview();
}

// O botão diz o que acontece, e só ele tem a cor de ação.
void NewCanvasDialog::SetupButtons(const QString& action) {
    QPushButton* ok = ui_->buttonBox->button(QDialogButtonBox::Ok);
    ok->setText(action);
    LiveTheme::Style(*ok, []() { return ThemeProject::NewCanvasModalTheme::ConfirmButtonStyle(); });
    for (QAbstractButton* button : ui_->buttonBox->buttons()) {
        button->setIcon(QIcon());
    }
}

void NewCanvasDialog::OnPresetChanged(int index) {
    if (index > 0 && index < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]))) {
        SetDimensions(kPresets[index].w, kPresets[index].h);
        spin_dpi_->setValue(kPresets[index].dpi);
        if (kPresets[index].margins) {
            MarginModels::Select(*ui_->comboMargins, MarginModels::Margins(*kPresets[index].margins), own_margins_);
        }
    }
}

void NewCanvasDialog::SetMarginTemplates(const std::vector<MarginTemplate>& own) {
    own_margins_ = own;
    const QSignalBlocker blocker(ui_->comboMargins);
    MarginModels::Fill(*ui_->comboMargins, UiText::tr("Sem margem"), own_margins_);
}

SheetMargins NewCanvasDialog::Margins() const {
    const MarginTemplate* model = MarginModels::Chosen(*ui_->comboMargins, own_margins_);
    return model ? model->margins : SheetMargins{};
}

void NewCanvasDialog::OnSwapDimensions() {
    SetDimensions(spin_height_->value(), spin_width_->value());
}

void NewCanvasDialog::SetDimensions(int width, int height) {
    {
        const QSignalBlocker width_blocker(spin_width_);
        const QSignalBlocker height_blocker(spin_height_);
        spin_width_->setValue(width);
        spin_height_->setValue(height);
    }
    OnLockRatioToggled(ui_->checkLockRatio->isChecked());   // a trava segue a proporção nova
    UpdatePreview();
}

void NewCanvasDialog::OnLockRatioToggled(bool locked) {
    ratio_ = locked ? QSize(spin_width_->value(), spin_height_->value()) : QSize();
}

void NewCanvasDialog::OnWidthChanged(int width) {
    if (!ratio_.isEmpty()) {
        const QSignalBlocker blocker(spin_height_);
        spin_height_->setValue(Proportional(width, ratio_.height(), ratio_.width()));
    }
    UpdatePreview();
}

void NewCanvasDialog::OnHeightChanged(int height) {
    if (!ratio_.isEmpty()) {
        const QSignalBlocker blocker(spin_width_);
        spin_width_->setValue(Proportional(height, ratio_.width(), ratio_.height()));
    }
    UpdatePreview();
}

void NewCanvasDialog::SetPreviewDocument(const QImage& thumbnail, const QColor& paper) {
    ui_->resizePreview->SetDocument(thumbnail, original_size_, paper);
}

// Medida mudada à mão deixa de ser a predefinição: o nome dela não pode continuar lá.
void NewCanvasDialog::KeepPresetHonest() {
    const PresetDef& preset = kPresets[std::max(0, combo_presets_->currentIndex())];
    if (preset.w > 0 && (preset.w != CanvasWidth() || preset.h != CanvasHeight() || preset.dpi != spin_dpi_->value())) {
        const QSignalBlocker blocker(combo_presets_);
        combo_presets_->setCurrentIndex(0);
    }
}

void NewCanvasDialog::UpdateSheet() {
    ui_->sheetPreview->SetSheet({QSize(CanvasWidth(), CanvasHeight()), CanvasDpi(), BackgroundColor(), Margins()});
    const auto centimeters = [this](int px) {
        return QLocale().toString(px / CanvasDpi() * kCentimetersPerInch, 'f', 1);
    };
    ui_->labelSheetSize->setText(UiText::tr("Impresso: %1 × %2 cm").arg(centimeters(CanvasWidth()), centimeters(CanvasHeight())));
}

void NewCanvasDialog::UpdatePreview() {
    KeepPresetHonest();
    if (original_size_.isEmpty()) {
        UpdateSheet();   // Novo Canvas: não há desenho para comparar
        return;
    }
    ui_->resizePreview->SetNewSize(QSize(CanvasWidth(), CanvasHeight()), SelectedAnchor());
    ui_->labelPreview->setText(ui_->resizePreview->LosesContent()
                                   ? UiText::tr("A parte tingida será descartada.")
                                   : UiText::tr("Nada do desenho é perdido."));
}

void NewCanvasDialog::OnBgColorChanged(int index) {
    btn_pick_color_->setVisible(index == 2);
    UpdatePreview();
}

void NewCanvasDialog::OnPickCustomColor() {
    QColor c = QColorDialog::getColor(custom_bg_color_, this, UiText::tr("Escolher Cor de Fundo"));
    if (c.isValid()) {
        custom_bg_color_ = c;
        btn_pick_color_->setStyleSheet(ThemeProject::NewCanvasModalTheme::ColorSwatchButtonStyle(c));
        UpdatePreview();
    }
}

void NewCanvasDialog::ConfigureForResize(int width, int height, double dpi) {
    setWindowTitle(UiText::tr("Tamanho do Canvas"));
    combo_presets_->setCurrentIndex(0);   // Personalizado

    // O diálogo novo limita a 16 px para evitar canvas inútil; redimensionar aceita o mesmo
    // contrato do motor (1..100000) para não encolher abaixo do que o arquivo permite.
    spin_width_->setRange(kMinCanvasDimensionPx, kMaxCanvasDimensionPx);
    spin_height_->setRange(kMinCanvasDimensionPx, kMaxCanvasDimensionPx);
    spin_dpi_->setRange(kMinCanvasDpi, kMaxCanvasDpi);
    original_size_ = QSize(width, height);
    ui_->resizePreview->SetDocument(QImage(), original_size_, Qt::white);
    SetDimensions(width, height);
    spin_dpi_->setValue(static_cast<int>(dpi));

    ui_->labelAnchor->setVisible(true);
    ui_->comboAnchor->setVisible(true);
    ui_->checkLockRatio->setVisible(true);
    ui_->groupPreview->setVisible(true);
    for (QWidget* only_new : std::initializer_list<QWidget*>{
             ui_->labelBackground, ui_->comboBackground, ui_->btnPickColor, ui_->labelMargins, ui_->comboMargins,
             ui_->sheetPreview, ui_->labelSheetSize}) {
        only_new->setVisible(false);
    }
    SetupButtons(UiText::tr("Aplicar"));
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
