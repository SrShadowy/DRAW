#include "hue_saturation_dialog.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../main_window/startmain.h"
#include "ui_hue_saturation_dialog.h"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"

namespace Draw {

HueSaturationDialog::HueSaturationDialog(StartMain& window, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::HueSaturationDialog>()), main_window_(window),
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

HueSaturationDialog::~HueSaturationDialog() = default;

void HueSaturationDialog::SetupUI() {
    // O layout vive em hue_saturation_dialog.ui; aqui ficam o tema, os nomes do estilo e as ligações.
    ui_->setupUi(this);
    const auto& modal_m = Theme::Active().metrics.modal;
    ui_->mainLayout->setSpacing(modal_m.filter_spacing_px);
    ui_->grid->setSpacing(modal_m.filter_grid_spacing_px);
    ui_->btnReset->setObjectName("cancelBtn");    // estilo secundário (QSS do tema)
    ui_->btnCancel->setObjectName("cancelBtn");

    slider_hue_ = ui_->sliderHue;
    spin_hue_ = ui_->spinHue;
    slider_saturation_ = ui_->sliderSaturation;
    spin_saturation_ = ui_->spinSaturation;
    slider_value_ = ui_->sliderValue;
    spin_value_ = ui_->spinValue;
    check_preview_ = ui_->checkPreview;
    ConnectSliderRow(slider_hue_, spin_hue_);
    ConnectSliderRow(slider_saturation_, spin_saturation_);
    ConnectSliderRow(slider_value_, spin_value_);

    connect(check_preview_, &QCheckBox::toggled, this, &HueSaturationDialog::OnPreviewToggled);
    connect(ui_->btnReset, &QPushButton::clicked, this, &HueSaturationDialog::OnResetClicked);
    connect(ui_->btnCancel, &QPushButton::clicked, this, &HueSaturationDialog::OnCancelClicked);
    connect(ui_->btnOk, &QPushButton::clicked, this, &HueSaturationDialog::OnOkClicked);
}

void HueSaturationDialog::ConnectSliderRow(QSlider* slider, QSpinBox* spin) {
    connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
    connect(slider, &QSlider::valueChanged, this, &HueSaturationDialog::OnValuesChanged);
}

void HueSaturationDialog::OnValuesChanged() {
    if (check_preview_->isChecked()) {
        ApplyCurrentValues();
    }
}

void HueSaturationDialog::OnPreviewToggled(bool checked) {
    if (checked) {
        ApplyCurrentValues();
    } else {
        RestoreOriginal();
    }
}

void HueSaturationDialog::OnResetClicked() {
    slider_hue_->setValue(0);
    slider_saturation_->setValue(0);
    slider_value_->setValue(0);
    RestoreOriginal();
}

void HueSaturationDialog::ApplyCurrentValues() {
    if (!canvas_ || !layer_ || !canvas_widget_) {
        return;
    }

    const int h = slider_hue_->value();
    const int s = slider_saturation_->value();
    const int v = slider_value_->value();

    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::ApplyHueSaturation(*canvas_, *layer_, h, s, v, base_tiles_, dirty);

    canvas_widget_->MarkTilesDirty(dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void HueSaturationDialog::RestoreOriginal() {
    if (!layer_ || !canvas_widget_) {
        return;
    }

    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::RestoreTiles(*layer_, base_tiles_, dirty);

    canvas_widget_->MarkTilesDirty(dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void HueSaturationDialog::OnOkClicked() {
    if (!canvas_ || !layer_ || !canvas_widget_) {
        accept();
        return;
    }

    const int h = slider_hue_->value();
    const int s = slider_saturation_->value();
    const int v = slider_value_->value();

    if (h != 0 || s != 0 || v != 0) {
        canvas_widget_->ShowBusyOverlay(UiText::tr("Aplicando..."));
        auto tx = canvas_widget_->BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Filtro: Matiz/Saturação"));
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

void HueSaturationDialog::OnCancelClicked() {
    RestoreOriginal();
    if (canvas_widget_) {
        canvas_widget_->HideBusyOverlay();
    }
    reject();
}

} // namespace Draw
