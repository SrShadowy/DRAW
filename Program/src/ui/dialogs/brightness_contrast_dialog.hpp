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
class BrightnessContrastDialog;
}

namespace Draw {

class CanvasWidget;

class BrightnessContrastDialog : public QDialog {
    Q_OBJECT
public:
    explicit BrightnessContrastDialog(StartMain& window, QWidget* parent = nullptr);
    ~BrightnessContrastDialog() override;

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

    std::unique_ptr<Ui::BrightnessContrastDialog> ui_;
    StartMain& main_window_;
    CanvasWidget* canvas_widget_ = nullptr;
    std::shared_ptr<Canvas> canvas_;
    Layer* layer_ = nullptr;

    std::unordered_map<uint64_t, TilePtr> base_tiles_;

    QSlider* slider_brightness_ = nullptr;
    QSpinBox* spin_brightness_ = nullptr;
    QSlider* slider_contrast_ = nullptr;
    QSpinBox* spin_contrast_ = nullptr;
    QCheckBox* check_preview_ = nullptr;

    bool is_applied_ = false;
};

} // namespace Draw
