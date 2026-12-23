#pragma once

#include <QWidget>
#include <QSpinBox>
#include <QTabWidget>
#include "color_bar_slider.hpp"
#include "../../core/base/types.hpp"

namespace Draw {

class ColorSlidersWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorSlidersWidget(QWidget* parent = nullptr);
    ~ColorSlidersWidget() override = default;

    void SetColor(Color32 color);
    Color32 CurrentColor() const noexcept { return current_color_; }

signals:
    void colorChanged(Color32 color);

private:
    void SetupRgbTab(QWidget* tab);
    void SetupHsvTab(QWidget* tab);
    void SetupLabTab(QWidget* tab);
    void SetupCmykTab(QWidget* tab);
    void SetupGrayTab(QWidget* tab);
    // Uma linha: letra, barra e caixa de número ligadas entre si. `object_name` identifica a barra.
    void AddRow(QWidget* tab, const QString& name, const char* object_name, int min_value, int max_value,
                ColorBarSlider*& slider, QSpinBox*& spin, void (ColorSlidersWidget::*on_changed)());
    void OnRgbSlidersChanged();
    void OnHsvSlidersChanged();
    void OnLabSlidersChanged();
    void OnCmykSlidersChanged();
    void OnGraySliderChanged();
    // As abas. A que originou a mudança não é recalculada: os sliders dela ficam onde a pessoa os pôs.
    enum class Tab { None, Rgb, Hsv, Lab, Cmyk, Gray };
    void ApplyColorFrom(Tab source, Color32 color);
    void UpdateUiFromColor(Tab source = Tab::None);
    void UpdateRgbSlidersFromColor();
    void UpdateHsvSlidersFromColor();
    void UpdateLabSlidersFromColor();
    void UpdateCmykSlidersFromColor();
    void UpdateGraySliderFromColor();
    // Cada barra mostra o que a cor viraria mexendo só naquele componente.
    void UpdateBarColors();

    Color32 current_color_{230, 40, 40, 255};
    bool updating_ = false;
    // O que os sliders H e S mostram quando a cor não define o valor: cinza, branco e preto não
    // têm matiz, e preto também não tem saturação. Sem isso o slider voltava para 0 sozinho.
    int kept_hue_ = 0;
    int kept_saturation_ = 0;

    ColorBarSlider* r_slider_ = nullptr;
    ColorBarSlider* g_slider_ = nullptr;
    ColorBarSlider* b_slider_ = nullptr;
    QSpinBox* r_spin_ = nullptr;
    QSpinBox* g_spin_ = nullptr;
    QSpinBox* b_spin_ = nullptr;

    ColorBarSlider* h_slider_ = nullptr;
    ColorBarSlider* s_slider_ = nullptr;
    ColorBarSlider* v_slider_ = nullptr;
    QSpinBox* h_spin_ = nullptr;
    QSpinBox* s_spin_ = nullptr;
    QSpinBox* v_spin_ = nullptr;

    ColorBarSlider* lab_l_slider_ = nullptr;
    ColorBarSlider* lab_a_slider_ = nullptr;
    ColorBarSlider* lab_b_slider_ = nullptr;
    QSpinBox* lab_l_spin_ = nullptr;
    QSpinBox* lab_a_spin_ = nullptr;
    QSpinBox* lab_b_spin_ = nullptr;

    ColorBarSlider* cyan_slider_ = nullptr;
    ColorBarSlider* magenta_slider_ = nullptr;
    ColorBarSlider* yellow_slider_ = nullptr;
    ColorBarSlider* key_slider_ = nullptr;
    QSpinBox* cyan_spin_ = nullptr;
    QSpinBox* magenta_spin_ = nullptr;
    QSpinBox* yellow_spin_ = nullptr;
    QSpinBox* key_spin_ = nullptr;

    ColorBarSlider* gray_slider_ = nullptr;
    QSpinBox* gray_spin_ = nullptr;
};

} // namespace Draw
