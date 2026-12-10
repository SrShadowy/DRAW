#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QSlider>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QBoxLayout>
#include "../../brush/brush_preset.hpp"
#include "../../brush/brush_tip.hpp"
#include "brush_test_pad_widget.hpp"

namespace Draw {

class BrushSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit BrushSettingsDialog(const BrushPreset& preset, QWidget* parent = nullptr);
    ~BrushSettingsDialog() override = default;

    [[nodiscard]] BrushPreset GetPreset() const;

private slots:
    void OnImportTipClicked();
    void OnResetTipClicked();
    void OnParamsUIChanged();
    void OnImportTextureClicked();

private:
    BrushPreset preset_;

    QLineEdit* edit_name_ = nullptr;
    QComboBox* combo_mode_ = nullptr;

    QLabel* label_tip_preview_ = nullptr;
    QLabel* label_tip_info_ = nullptr;

    QSlider* slider_spacing_ = nullptr;
    QLabel* label_spacing_val_ = nullptr;

    QSlider* slider_angle_ = nullptr;
    QLabel* label_angle_val_ = nullptr;

    QCheckBox* check_follow_dir_ = nullptr;

    QSlider* slider_roundness_ = nullptr;
    QLabel* label_roundness_val_ = nullptr;

    QSlider* slider_hardness_ = nullptr;
    QLabel* label_hardness_val_ = nullptr;

    QSlider* slider_density_ = nullptr;
    QLabel* label_density_val_ = nullptr;

    QSlider* slider_blend_ = nullptr;
    QLabel* label_blend_val_ = nullptr;

    QSlider* slider_dilution_ = nullptr;
    QLabel* label_dilution_val_ = nullptr;

    QSlider* slider_persistence_ = nullptr;
    QLabel* label_persistence_val_ = nullptr;

    QComboBox* combo_smudge_mix_ = nullptr;
    QSlider* slider_smudge_paint_ = nullptr;
    QLabel* label_smudge_paint_val_ = nullptr;
    QSlider* slider_smudge_tip_mix_ = nullptr;
    QLabel* label_smudge_tip_mix_val_ = nullptr;

    QSlider* slider_scatter_ = nullptr;
    QLabel* label_scatter_val_ = nullptr;
    QSlider* slider_dab_count_ = nullptr;
    QLabel* label_dab_count_val_ = nullptr;
    QSlider* slider_size_jitter_ = nullptr;
    QLabel* label_size_jitter_val_ = nullptr;
    QSlider* slider_opacity_jitter_ = nullptr;
    QLabel* label_opacity_jitter_val_ = nullptr;
    QSlider* slider_rotation_jitter_ = nullptr;
    QLabel* label_rotation_jitter_val_ = nullptr;

    QCheckBox* check_sketch_ = nullptr;
    QSlider* slider_sketch_width_ = nullptr;
    QLabel* label_sketch_width_val_ = nullptr;
    QSlider* slider_sketch_offset_ = nullptr;
    QLabel* label_sketch_offset_val_ = nullptr;
    QSlider* slider_sketch_density_ = nullptr;
    QLabel* label_sketch_density_val_ = nullptr;

    QCheckBox* check_airbrush_ = nullptr;
    QSlider* slider_airbrush_rate_ = nullptr;
    QLabel* label_airbrush_rate_val_ = nullptr;
    QLabel* label_texture_info_ = nullptr;
    QComboBox* combo_texture_mode_ = nullptr;
    QSlider* slider_texture_strength_ = nullptr;
    QLabel* label_texture_strength_val_ = nullptr;
    QSlider* slider_texture_min_ = nullptr;
    QLabel* label_texture_min_val_ = nullptr;

    BrushTestPadWidget* test_pad_ = nullptr;

    void SetupUI();
    void UpdateTipPreview();
    void SetupExtrasTabs(QBoxLayout* column);   // brush_settings_dialog_extras.cpp
    void SetupVariationBox(QBoxLayout* column);
    void SetupSketchBox(QBoxLayout* column);
    void SetupTextureBox(QBoxLayout* column);
    void UpdateTextureInfo();
    QSlider* CreateSliderRow(QBoxLayout* parent, const QString& title, int min_val, int max_val, int cur_val, QLabel*& val_label, const QString& suffix = "%");
};

} // namespace Draw
