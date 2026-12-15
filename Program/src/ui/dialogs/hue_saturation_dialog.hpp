#pragma once

#include <QDialog>
#include <QSlider>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <memory>
#include <unordered_map>
#include <vector>
#include "../../core/canvas/canvas.hpp"
#include "../../filters/filter_runner.hpp"

class StartMain;
namespace Ui {
class HueSaturationDialog;
}

namespace Draw {

class CanvasWidget;

class HueSaturationDialog : public QDialog {
    Q_OBJECT
public:
    explicit HueSaturationDialog(StartMain& window, QWidget* parent = nullptr);
    ~HueSaturationDialog() override;

private slots:
    void OnValuesChanged();
    void OnPreviewToggled(bool checked);
    void OnResetClicked();
    void OnOkClicked();
    void OnCancelClicked();

private:
    void SetupUI();
    void ConnectSliderRow(QSlider* slider, QSpinBox* spin);
    void ApplyCurrentValues();
    void RestoreOriginal();

    std::unique_ptr<Ui::HueSaturationDialog> ui_;
    StartMain& main_window_;
    CanvasWidget* canvas_widget_ = nullptr;
    std::shared_ptr<Canvas> canvas_;
    Layer* layer_ = nullptr;

    std::unordered_map<uint64_t, TilePtr> base_tiles_;

    QSlider* slider_hue_ = nullptr;
    QSpinBox* spin_hue_ = nullptr;
    QSlider* slider_saturation_ = nullptr;
    QSpinBox* spin_saturation_ = nullptr;
    QSlider* slider_value_ = nullptr;
    QSpinBox* spin_value_ = nullptr;
    QCheckBox* check_preview_ = nullptr;

    bool is_applied_ = false;
};

} // namespace Draw
