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
    void OnRgbSlidersChanged();
    void OnHsvSlidersChanged();
    void UpdateUiFromColor();
    void UpdateRgbSlidersFromColor();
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
};

} // namespace Draw
