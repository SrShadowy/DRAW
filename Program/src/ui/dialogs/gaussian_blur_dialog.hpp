#pragma once

#include <QDialog>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <memory>
#include <unordered_map>
#include <vector>
#include "../../core/canvas/canvas.hpp"
#include "../../filters/filter_runner.hpp"

#include <atomic>

class StartMain;
namespace Ui {
class GaussianBlurDialog;
}

namespace Draw {

class CanvasWidget;

class GaussianBlurDialog : public QDialog {
    Q_OBJECT
public:
    explicit GaussianBlurDialog(StartMain& window, QWidget* parent = nullptr);
    ~GaussianBlurDialog() override;

private slots:
    void OnRadiusChanged();
    void OnPreviewToggled(bool checked);
    void OnResetClicked();
    void OnOkClicked();
    void OnCancelClicked();

private:
    void SetupUI();
    void ConnectRadiusControls();
    void ApplyCurrentValues();
    void DispatchWorker(float radius);
    void ApplyComputedPreview(float radius,
                              const std::unordered_map<uint64_t, TilePtr>& computed,
                              const std::vector<std::pair<int32_t, int32_t>>& dirty);
    void RestoreOriginal();

    std::unique_ptr<Ui::GaussianBlurDialog> ui_;
    StartMain& main_window_;
    CanvasWidget* canvas_widget_ = nullptr;
    std::shared_ptr<Canvas> canvas_;
    Layer* layer_ = nullptr;

    std::shared_ptr<std::unordered_map<uint64_t, TilePtr>> base_tiles_;

    QSlider* slider_radius_ = nullptr;
    QDoubleSpinBox* spin_radius_ = nullptr;
    QCheckBox* check_preview_ = nullptr;

    bool is_applied_ = false;
    bool worker_running_ = false;
    bool has_pending_radius_ = false;
    float pending_radius_ = 0.0f;
    float last_applied_radius_ = -1.0f;
    uint64_t generation_counter_ = 0;
};

} // namespace Draw
