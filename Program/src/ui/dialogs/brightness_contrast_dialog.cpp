#include "brightness_contrast_dialog.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../main_window/startmain.h"
#include "ui_brightness_contrast_dialog.h"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"

namespace Draw {

BrightnessContrastDialog::BrightnessContrastDialog(StartMain& window, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::BrightnessContrastDialog>()), main_window_(window),
      canvas_widget_(window.GetCanvasWidget()), canvas_(window.ActiveCanvas()) {
    ThemeProject::FilterModalTheme::Apply(this);

    if (canvas_) {
        layer_ = canvas_->ActiveLayer();
        if (layer_) {
            FilterRunner::CaptureLayerTiles(*canvas_, *layer_, base_tiles_);
        }
    }

    SetupUI();
}

BrightnessContrastDialog::~BrightnessContrastDialog() = default;

void BrightnessContrastDialog::SetupUI() {
    // O layout vive em brightness_contrast_dialog.ui; aqui ficam o tema, os nomes do estilo e as ligações.
    ui_->setupUi(this);
    const auto& modal_m = Theme::Active().metrics.modal;
    ui_->mainLayout->setSpacing(modal_m.filter_spacing_px);
    ui_->grid->setSpacing(modal_m.filter_grid_spacing_px);
    ui_->btnReset->setObjectName("cancelBtn");    // estilo secundário (QSS do tema)
    ui_->btnCancel->setObjectName("cancelBtn");

    slider_brightness_ = ui_->sliderBrightness;
    spin_brightness_ = ui_->spinBrightness;
    slider_contrast_ = ui_->sliderContrast;
    spin_contrast_ = ui_->spinContrast;
    check_preview_ = ui_->checkPreview;
    ConnectSliderRow(slider_brightness_, spin_brightness_);
    ConnectSliderRow(slider_contrast_, spin_contrast_);

    connect(check_preview_, &QCheckBox::toggled, this, &BrightnessContrastDialog::OnPreviewToggled);
    connect(ui_->btnReset, &QPushButton::clicked, this, &BrightnessContrastDialog::OnResetClicked);
    connect(ui_->btnCancel, &QPushButton::clicked, this, &BrightnessContrastDialog::OnCancelClicked);
    connect(ui_->btnOk, &QPushButton::clicked, this, &BrightnessContrastDialog::OnOkClicked);
}

void BrightnessContrastDialog::ConnectSliderRow(QSlider* slider, QSpinBox* spin) {
    connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
    connect(slider, &QSlider::valueChanged, this, &BrightnessContrastDialog::OnValuesChanged);
}

void BrightnessContrastDialog::OnValuesChanged() {
    if (check_preview_->isChecked()) {
        ApplyCurrentValues();
    }
}

void BrightnessContrastDialog::OnPreviewToggled(bool checked) {
    if (checked) {
        ApplyCurrentValues();
    } else {
        RestoreOriginal();
    }
}

void BrightnessContrastDialog::OnResetClicked() {
    slider_brightness_->setValue(0);
    slider_contrast_->setValue(0);
    RestoreOriginal();
}

void BrightnessContrastDialog::ApplyCurrentValues() {
    if (!canvas_ || !layer_ || !canvas_widget_) {
        return;
    }

    const int b = slider_brightness_->value();
    const int c = slider_contrast_->value();

    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::ApplyBrightnessContrast(*canvas_, *layer_, b, c, base_tiles_, dirty);

    canvas_widget_->MarkTilesDirty(dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void BrightnessContrastDialog::RestoreOriginal() {
    if (!layer_ || !canvas_widget_) {
        return;
    }

    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::RestoreTiles(*layer_, base_tiles_, dirty);

    canvas_widget_->MarkTilesDirty(dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void BrightnessContrastDialog::OnOkClicked() {
    if (!canvas_ || !layer_ || !canvas_widget_) {
        accept();
        return;
    }

    const int b = slider_brightness_->value();
    const int c = slider_contrast_->value();

    if (b != 0 || c != 0) {
        canvas_widget_->ShowBusyOverlay(UiText::tr("Aplicando..."));
        // Registra transação formal de histórico com snapshot prévio
        auto tx = canvas_widget_->BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Filtro: Brilho/Contraste"));
        tx.CaptureOldTiles(layer_->Id(), base_tiles_);
        tx.Commit();
        canvas_widget_->CoopSubmitTransaction(tx);

        canvas_->SetModified(true);
        main_window_.MarkDocumentModified();
        canvas_widget_->HideBusyOverlay();
    } else {
        RestoreOriginal();
    }

    is_applied_ = true;
    accept();
}

void BrightnessContrastDialog::OnCancelClicked() {
    RestoreOriginal();
    if (canvas_widget_) {
        canvas_widget_->HideBusyOverlay();
    }
    reject();
}

} // namespace Draw
