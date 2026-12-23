#include "color_sliders_widget.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QColor>

namespace Draw {

namespace {

constexpr int kChannelMax = 255;
constexpr int kPercentMax = 100;
constexpr int kHueMax = 359;
// Barra de matiz: uma parada em cada cor pura, com o vermelho nas duas pontas.
constexpr int kHueStops = 6;
constexpr int kHueStopDeg = 60;

[[nodiscard]] QColor HsvColor(int hue, int saturation, int value) {
    return QColor::fromHsvF(static_cast<float>(hue) / (kHueStops * kHueStopDeg),
                            static_cast<float>(saturation) / kPercentMax, static_cast<float>(value) / kPercentMax);
}

[[nodiscard]] QGradientStops HueStops() {
    QGradientStops stops;
    for (int i = 0; i <= kHueStops; ++i) {
        stops.append({static_cast<double>(i) / kHueStops, HsvColor(i % kHueStops * kHueStopDeg, kPercentMax, kPercentMax)});
    }
    return stops;
}

} // namespace

ColorSlidersWidget::ColorSlidersWidget(QWidget* parent)
    : QWidget(parent) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px);
    main_layout->setSpacing(panel_m.brush_grid_spacing_px);

    auto* tabs = new QTabWidget(this);
    tabs->setStyleSheet(ThemeProject::WorkspaceWidgetsTheme::ColorSlidersTabsStyle());

    auto* rgb_tab = new QWidget();
    SetupRgbTab(rgb_tab);
    tabs->addTab(rgb_tab, "RGB");

    auto* hsv_tab = new QWidget();
    SetupHsvTab(hsv_tab);
    tabs->addTab(hsv_tab, "HSV");

    main_layout->addWidget(tabs);
    // Fica debaixo da roda de cores: ocupa só a altura das três linhas, o resto é da roda.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    UpdateUiFromColor();
}

void ColorSlidersWidget::SetupRgbTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(3);

    auto add_row = [this, layout, tab](const QString& name, ColorBarSlider*& slider, QSpinBox*& spin) {
        auto* row = new QHBoxLayout();
        auto* lbl = new QLabel(name, tab);
        lbl->setFixedWidth(14);
        slider = new ColorBarSlider(tab);
        slider->setRange(0, kChannelMax);
        spin = new QSpinBox(tab);
        spin->setRange(0, kChannelMax);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setFixedWidth(36);

        connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
        connect(slider, &QSlider::valueChanged, this, &ColorSlidersWidget::OnRgbSlidersChanged);

        row->addWidget(lbl);
        row->addWidget(slider);
        row->addWidget(spin);
        layout->addLayout(row);
    };

    add_row("R", r_slider_, r_spin_);
    add_row("G", g_slider_, g_spin_);
    add_row("B", b_slider_, b_spin_);
}

void ColorSlidersWidget::SetupHsvTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(3);

    auto add_row = [this, layout, tab](const QString& name, int max_val, ColorBarSlider*& slider, QSpinBox*& spin) {
        auto* row = new QHBoxLayout();
        auto* lbl = new QLabel(name, tab);
        lbl->setFixedWidth(14);
        slider = new ColorBarSlider(tab);
        slider->setRange(0, max_val);
        spin = new QSpinBox(tab);
        spin->setRange(0, max_val);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setFixedWidth(36);

        connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
        connect(slider, &QSlider::valueChanged, this, &ColorSlidersWidget::OnHsvSlidersChanged);

        row->addWidget(lbl);
        row->addWidget(slider);
        row->addWidget(spin);
        layout->addLayout(row);
    };

    add_row("H", kHueMax, h_slider_, h_spin_);
    add_row("S", kPercentMax, s_slider_, s_spin_);
    add_row("V", kPercentMax, v_slider_, v_spin_);
    h_slider_->SetStops(HueStops());   // a matiz mostra sempre as cores puras: num cinza a barra seria toda igual
}

void ColorSlidersWidget::SetColor(Color32 color) {
    if (color == current_color_) {
        return;
    }
    current_color_ = color;
    UpdateUiFromColor();
}

void ColorSlidersWidget::UpdateRgbSlidersFromColor() {
    if (!r_slider_) {
        return;
    }
    r_slider_->setValue(current_color_.r);
    g_slider_->setValue(current_color_.g);
    b_slider_->setValue(current_color_.b);
}

void ColorSlidersWidget::UpdateUiFromColor() {
    updating_ = true;
    UpdateRgbSlidersFromColor();
    if (h_slider_) {
        QColor qcol(current_color_.r, current_color_.g, current_color_.b);
        // hsvHue() é -1 quando a cor não tem matiz: o slider fica onde estava.
        if (qcol.hsvHue() >= 0) {
            kept_hue_ = std::min(qcol.hsvHue(), h_slider_->maximum());
        }
        if (qcol.value() > 0) {
            kept_saturation_ = static_cast<int>(qcol.hsvSaturationF() * 100.0f);
        }
        h_slider_->setValue(kept_hue_);
        s_slider_->setValue(kept_saturation_);
        v_slider_->setValue(static_cast<int>(qcol.valueF() * 100.0f));
    }
    updating_ = false;
    UpdateBarColors();
}

void ColorSlidersWidget::UpdateBarColors() {
    // Entre as duas pontas a cor anda em linha reta no RGB, tanto nos canais quanto em S e V.
    const int r = current_color_.r;
    const int g = current_color_.g;
    const int b = current_color_.b;
    r_slider_->SetStops({{0, QColor(0, g, b)}, {1, QColor(kChannelMax, g, b)}});
    g_slider_->SetStops({{0, QColor(r, 0, b)}, {1, QColor(r, kChannelMax, b)}});
    b_slider_->SetStops({{0, QColor(r, g, 0)}, {1, QColor(r, g, kChannelMax)}});
    const int hue = h_slider_->value();
    const int saturation = s_slider_->value();
    const int value = v_slider_->value();
    s_slider_->SetStops({{0, HsvColor(hue, 0, value)}, {1, HsvColor(hue, kPercentMax, value)}});
    v_slider_->SetStops({{0, QColor(Qt::black)}, {1, HsvColor(hue, saturation, kPercentMax)}});
}

void ColorSlidersWidget::OnRgbSlidersChanged() {
    if (updating_) {
        return;
    }
    current_color_ = Color32(r_slider_->value(), g_slider_->value(), b_slider_->value(), 255);
    UpdateUiFromColor();
    emit colorChanged(current_color_);
}

void ColorSlidersWidget::OnHsvSlidersChanged() {
    if (updating_) {
        return;
    }
    float h = h_slider_->value() / 360.0f;
    float s = s_slider_->value() / 100.0f;
    float v = v_slider_->value() / 100.0f;
    QColor qcol = QColor::fromHsvF(h, s, v);
    current_color_ = Color32(qcol.red(), qcol.green(), qcol.blue(), 255);
    // Os sliders HSV já mostram o que a pessoa pôs: só os de RGB acompanham. Recalcular H e S a
    // partir da cor os faria pular (cor sem matiz) ou tremer (arredondamento em 8 bits).
    kept_hue_ = h_slider_->value();
    kept_saturation_ = s_slider_->value();
    updating_ = true;
    UpdateRgbSlidersFromColor();
    updating_ = false;
    UpdateBarColors();
    emit colorChanged(current_color_);
}

} // namespace Draw
