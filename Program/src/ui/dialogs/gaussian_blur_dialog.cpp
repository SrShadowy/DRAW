#include "gaussian_blur_dialog.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../main_window/startmain.h"
#include "ui_gaussian_blur_dialog.h"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QThreadPool>

namespace Draw {

GaussianBlurDialog::GaussianBlurDialog(StartMain& window, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::GaussianBlurDialog>()), main_window_(window),
      canvas_widget_(window.GetCanvasWidget()), canvas_(window.ActiveCanvas()),
      base_tiles_(std::make_shared<std::unordered_map<uint64_t, TilePtr>>()) {
    ThemeProject::FilterModalTheme::Apply(this);

    if (canvas_) {
        layer_ = canvas_->ActiveLayer();
        if (layer_) {
            // Expande margem prévia para acomodar difusão gaussiana
            FilterRunner::CaptureLayerTiles(*canvas_, *layer_, *base_tiles_, 50.0f);
        }
    }

    SetupUI();
}

void GaussianBlurDialog::SetupUI() {
    // O layout vive em gaussian_blur_dialog.ui; aqui ficam o tema, os nomes do estilo e as ligações.
    ui_->setupUi(this);
    const auto& modal_m = Theme::Active().metrics.modal;
    ui_->mainLayout->setSpacing(modal_m.filter_spacing_px);
    ui_->grid->setSpacing(modal_m.filter_grid_spacing_px);
    ui_->btnReset->setObjectName("cancelBtn");    // estilo secundário (QSS do tema)
    ui_->btnCancel->setObjectName("cancelBtn");

    slider_radius_ = ui_->sliderRadius;
    spin_radius_ = ui_->spinRadius;
    check_preview_ = ui_->checkPreview;
    ConnectRadiusControls();
    connect(check_preview_, &QCheckBox::toggled, this, &GaussianBlurDialog::OnPreviewToggled);
    connect(ui_->btnReset, &QPushButton::clicked, this, &GaussianBlurDialog::OnResetClicked);
    connect(ui_->btnCancel, &QPushButton::clicked, this, &GaussianBlurDialog::OnCancelClicked);
    connect(ui_->btnOk, &QPushButton::clicked, this, &GaussianBlurDialog::OnOkClicked);

    if (check_preview_->isChecked()) {
        ApplyCurrentValues();
    }
}

// Slider em décimos de px <-> spin em px: cada lado atualiza o outro sem eco.
void GaussianBlurDialog::ConnectRadiusControls() {
    connect(slider_radius_, &QSlider::valueChanged, this, [this](int val) {
        spin_radius_->blockSignals(true);
        spin_radius_->setValue(static_cast<double>(val) / 10.0);
        spin_radius_->blockSignals(false);
        OnRadiusChanged();
    });
    connect(spin_radius_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double val) {
        slider_radius_->blockSignals(true);
        slider_radius_->setValue(static_cast<int>(std::round(val * 10.0)));
        slider_radius_->blockSignals(false);
        OnRadiusChanged();
    });
}

void GaussianBlurDialog::OnRadiusChanged() {
    if (check_preview_->isChecked()) {
        ApplyCurrentValues();
    }
}

GaussianBlurDialog::~GaussianBlurDialog() {
    generation_counter_++;
    has_pending_radius_ = false;
    if (canvas_widget_) {
        canvas_widget_->HideBusyOverlay();
    }
    if (!is_applied_) {
        RestoreOriginal();
    }
}

void GaussianBlurDialog::OnPreviewToggled(bool checked) {
    if (checked) {
        ApplyCurrentValues();
    } else {
        generation_counter_++;
        has_pending_radius_ = false;
        RestoreOriginal();
        if (canvas_widget_) {
            canvas_widget_->HideBusyOverlay();
        }
    }
}

void GaussianBlurDialog::OnResetClicked() {
    generation_counter_++;
    has_pending_radius_ = false;
    spin_radius_->setValue(0.0);
    RestoreOriginal();
    if (canvas_widget_) {
        canvas_widget_->HideBusyOverlay();
    }
}

void GaussianBlurDialog::ApplyCurrentValues() {
    if (!canvas_ || !layer_ || !canvas_widget_) {
        return;
    }

    const float r = static_cast<float>(spin_radius_->value());
    if (r <= 0.1f) {
        generation_counter_++;
        has_pending_radius_ = false;
        RestoreOriginal();
        if (!worker_running_) {
            canvas_widget_->HideBusyOverlay();
        }
        return;
    }

    if (worker_running_) {
        pending_radius_ = r;
        has_pending_radius_ = true;
        return;
    }

    DispatchWorker(r);
}

void GaussianBlurDialog::DispatchWorker(float radius) {
    worker_running_ = true;
    has_pending_radius_ = false;
    const uint64_t token = ++generation_counter_;
    canvas_widget_->ShowBusyOverlay(UiText::tr("Aplicando..."));

    auto canvas = canvas_;
    auto base_tiles = base_tiles_;

    QThreadPool::globalInstance()->start([this, canvas, base_tiles, radius, token]() {
        auto computed = std::make_shared<std::unordered_map<uint64_t, TilePtr>>();
        auto dirty = std::make_shared<std::vector<std::pair<int32_t, int32_t>>>();

        if (canvas && canvas->ActiveLayer() && base_tiles) {
            FilterRunner::ComputeGaussianBlur(*canvas, *canvas->ActiveLayer(), radius,
                                              *base_tiles, *computed, *dirty);
        }

        QMetaObject::invokeMethod(this, [this, radius, token, computed, dirty]() {
            if (token == generation_counter_) {
                ApplyComputedPreview(radius, *computed, *dirty);
            }

            if (has_pending_radius_ && check_preview_->isChecked()) {
                const float next_r = pending_radius_;
                has_pending_radius_ = false;
                if (next_r <= 0.1f) {
                    worker_running_ = false;
                    RestoreOriginal();
                    if (canvas_widget_) {
                        canvas_widget_->HideBusyOverlay();
                    }
                } else {
                    DispatchWorker(next_r);
                }
            } else {
                worker_running_ = false;
                if (canvas_widget_) {
                    canvas_widget_->HideBusyOverlay();
                }
            }
        }, Qt::QueuedConnection);
    });
}

void GaussianBlurDialog::ApplyComputedPreview(
    float radius,
    const std::unordered_map<uint64_t, TilePtr>& computed,
    const std::vector<std::pair<int32_t, int32_t>>& dirty) {
    if (!canvas_widget_ || !layer_ || !base_tiles_) {
        return;
    }

    std::vector<std::pair<int32_t, int32_t>> all_dirty = dirty;
    for (const auto& [key, orig_t] : *base_tiles_) {
        if (computed.find(key) != computed.end()) {
            continue;
        }
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (orig_t) {
            Tile* cur = layer_->Grid().GetOrCreateTile(tx, ty);
            if (cur) {
                *cur = *orig_t;
                cur->BumpRevision();
            }
        } else {
            layer_->Grid().RemoveTile(tx, ty);
        }
        all_dirty.push_back({tx, ty});
    }

    for (const auto& [key, tile] : computed) {
        if (!tile) {
            continue;
        }
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        Tile* cur = layer_->Grid().GetOrCreateTile(tx, ty);
        if (cur) {
            *cur = *tile;
            cur->BumpRevision();
        }
    }

    layer_->Grid().PruneEmptyTiles();
    layer_->BumpRevision();
    last_applied_radius_ = radius;
    canvas_widget_->MarkTilesDirty(all_dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void GaussianBlurDialog::RestoreOriginal() {
    if (!layer_ || !canvas_widget_ || !base_tiles_) {
        return;
    }

    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::RestoreTiles(*layer_, *base_tiles_, dirty);
    last_applied_radius_ = 0.0f;

    canvas_widget_->MarkTilesDirty(dirty);
    canvas_widget_->FlushPendingDirtyTiles();
    canvas_widget_->update();
}

void GaussianBlurDialog::OnOkClicked() {
    if (!canvas_ || !layer_ || !canvas_widget_ || !base_tiles_) {
        accept();
        return;
    }

    const float r = static_cast<float>(spin_radius_->value());
    generation_counter_++;
    has_pending_radius_ = false;

    if (r > 0.1f) {
        if (!check_preview_->isChecked() || std::abs(last_applied_radius_ - r) > 1e-3f) {
            std::vector<std::pair<int32_t, int32_t>> dirty;
            FilterRunner::ApplyGaussianBlur(*canvas_, *layer_, r, *base_tiles_, dirty);
            canvas_widget_->MarkTilesDirty(dirty);
            canvas_widget_->FlushPendingDirtyTiles();
            canvas_widget_->update();
        }

        auto tx = canvas_widget_->BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Filtro: Desfoque Gaussiano"));
        tx.CaptureOldTiles(layer_->Id(), *base_tiles_);
        tx.Commit();
        canvas_widget_->CoopSubmitTransaction(tx);

        canvas_->SetModified(true);
        main_window_.MarkDocumentModified();
    } else {
        RestoreOriginal();
    }

    canvas_widget_->HideBusyOverlay();
    is_applied_ = true;
    accept();
}

void GaussianBlurDialog::OnCancelClicked() {
    generation_counter_++;
    has_pending_radius_ = false;
    RestoreOriginal();
    if (canvas_widget_) {
        canvas_widget_->HideBusyOverlay();
    }
    reject();
}

} // namespace Draw
