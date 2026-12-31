#include "color_sliders_widget.hpp"
#include "color_lab.hpp"
#include "../../core/effects/blend_modes.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QColor>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kChannelMax = 255;
constexpr int kPercentMax = 100;
constexpr int kHueMax = 359;
constexpr int kLabAxisMin = -128;
constexpr int kLabAxisMax = 127;
constexpr int kSpinWidthPx = 44;   // cabe "-112", do Lab
constexpr int kTabMarginPx = 4;
constexpr int kRowSpacingPx = 3;
// Paradas das barras do Lab: nele a cor não anda em linha reta no RGB, duas pontas não bastam.
constexpr int kLabStops = 16;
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

// Barra de um componente do Lab, com os outros dois parados no valor de agora.
[[nodiscard]] QGradientStops LabStops(LabColor lab, double LabColor::*component, int min_value, int max_value) {
    QGradientStops stops;
    for (int i = 0; i <= kLabStops; ++i) {
        const double along = static_cast<double>(i) / kLabStops;
        lab.*component = min_value + along * (max_value - min_value);
        const Color32 color = ColorFromLab(lab);
        stops.append({along, QColor(color.r, color.g, color.b)});
    }
    return stops;
}

// CMYK pela conta direta, sem perfil de impressão: serve para escolher cor, não para prever a gráfica.
[[nodiscard]] QColor CmykColor(int cyan, int magenta, int yellow, int key) {
    const auto channel = [key](int ink) {
        const double light = static_cast<double>((kPercentMax - ink) * (kPercentMax - key));
        return static_cast<int>(std::lround(kChannelMax * light / (kPercentMax * kPercentMax)));
    };
    return QColor(channel(cyan), channel(magenta), channel(yellow));
}

[[nodiscard]] int RoundedPercent(int part, int whole) {
    return static_cast<int>(std::lround(static_cast<double>(part) * kPercentMax / whole));
}

// O QTabWidget reserva a altura da aba mais alta. O CMYK tem uma linha a mais que as outras: aqui ela
// só ocupa espaço (que sai da roda de cores) com a aba dele aberta. A primeira aba dá a altura mínima.
class ColorModelTabs : public QTabWidget {
public:
    explicit ColorModelTabs(QWidget* parent) : QTabWidget(parent) {
        connect(this, &QTabWidget::currentChanged, this, [this] { updateGeometry(); });
    }

    [[nodiscard]] QSize sizeHint() const override {
        return WithoutHiddenRows(QTabWidget::sizeHint(), &QWidget::sizeHint);
    }

    [[nodiscard]] QSize minimumSizeHint() const override {
        return WithoutHiddenRows(QTabWidget::minimumSizeHint(), &QWidget::minimumSizeHint);
    }

private:
    [[nodiscard]] QSize WithoutHiddenRows(QSize size, QSize (QWidget::*hint)() const) const {
        if (count() == 0) {
            return size;
        }
        int tallest = 0;
        for (int i = 0; i < count(); ++i) {
            tallest = std::max(tallest, (widget(i)->*hint)().height());
        }
        const int shown = std::max((widget(0)->*hint)().height(), (currentWidget()->*hint)().height());
        size.rheight() -= tallest - shown;
        return size;
    }
};

void AddTabLayout(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(kTabMarginPx, kTabMarginPx, kTabMarginPx, kTabMarginPx);
    layout->setSpacing(kRowSpacingPx);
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

    auto* tabs = new ColorModelTabs(this);
    LiveTheme::Style(*tabs, []() { return ThemeProject::WorkspaceWidgetsTheme::ColorSlidersTabsStyle(); });

    auto* rgb_tab = new QWidget();
    SetupRgbTab(rgb_tab);
    tabs->addTab(rgb_tab, "RGB");

    auto* hsv_tab = new QWidget();
    SetupHsvTab(hsv_tab);
    tabs->addTab(hsv_tab, "HSV");

    auto* lab_tab = new QWidget();
    SetupLabTab(lab_tab);
    tabs->addTab(lab_tab, "LAB");

    auto* cmyk_tab = new QWidget();
    SetupCmykTab(cmyk_tab);
    tabs->addTab(cmyk_tab, "CMYK");

    auto* gray_tab = new QWidget();
    SetupGrayTab(gray_tab);
    tabs->addTab(gray_tab, "B/W");

    main_layout->addWidget(tabs);
    // Fica debaixo da roda de cores: ocupa só a altura das três linhas, o resto é da roda.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    UpdateUiFromColor();
}

void ColorSlidersWidget::AddRow(QWidget* tab, const QString& name, const char* object_name, int min_value,
                                int max_value, ColorBarSlider*& slider, QSpinBox*& spin,
                                void (ColorSlidersWidget::*on_changed)()) {
    auto* layout = static_cast<QVBoxLayout*>(tab->layout());
    auto* row = new QHBoxLayout();
    auto* lbl = new QLabel(name, tab);
    lbl->setFixedWidth(14);
    slider = new ColorBarSlider(tab);
    slider->setObjectName(QLatin1String(object_name));
    slider->setRange(min_value, max_value);
    spin = new QSpinBox(tab);
    spin->setRange(min_value, max_value);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setFixedWidth(kSpinWidthPx);

    connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
    connect(slider, &QSlider::valueChanged, this, on_changed);

    row->addWidget(lbl);
    row->addWidget(slider);
    row->addWidget(spin);
    layout->addLayout(row);
}

void ColorSlidersWidget::SetupRgbTab(QWidget* tab) {
    AddTabLayout(tab);
    const auto changed = &ColorSlidersWidget::OnRgbSlidersChanged;
    AddRow(tab, "R", "rgbRed", 0, kChannelMax, r_slider_, r_spin_, changed);
    AddRow(tab, "G", "rgbGreen", 0, kChannelMax, g_slider_, g_spin_, changed);
    AddRow(tab, "B", "rgbBlue", 0, kChannelMax, b_slider_, b_spin_, changed);
}

void ColorSlidersWidget::SetupHsvTab(QWidget* tab) {
    AddTabLayout(tab);
    const auto changed = &ColorSlidersWidget::OnHsvSlidersChanged;
    AddRow(tab, "H", "hsvHue", 0, kHueMax, h_slider_, h_spin_, changed);
    AddRow(tab, "S", "hsvSaturation", 0, kPercentMax, s_slider_, s_spin_, changed);
    AddRow(tab, "V", "hsvValue", 0, kPercentMax, v_slider_, v_spin_, changed);
    h_slider_->SetStops(HueStops());   // a matiz mostra sempre as cores puras: num cinza a barra seria toda igual
}

void ColorSlidersWidget::SetupLabTab(QWidget* tab) {
    AddTabLayout(tab);
    const auto changed = &ColorSlidersWidget::OnLabSlidersChanged;
    AddRow(tab, "L", "labLightness", 0, kPercentMax, lab_l_slider_, lab_l_spin_, changed);
    AddRow(tab, "a", "labA", kLabAxisMin, kLabAxisMax, lab_a_slider_, lab_a_spin_, changed);
    AddRow(tab, "b", "labB", kLabAxisMin, kLabAxisMax, lab_b_slider_, lab_b_spin_, changed);
    lab_a_slider_->setToolTip(tr("Do verde ao magenta"));
    lab_b_slider_->setToolTip(tr("Do azul ao amarelo"));
}

void ColorSlidersWidget::SetupCmykTab(QWidget* tab) {
    AddTabLayout(tab);
    const auto changed = &ColorSlidersWidget::OnCmykSlidersChanged;
    AddRow(tab, "C", "cmykCyan", 0, kPercentMax, cyan_slider_, cyan_spin_, changed);
    AddRow(tab, "M", "cmykMagenta", 0, kPercentMax, magenta_slider_, magenta_spin_, changed);
    AddRow(tab, "Y", "cmykYellow", 0, kPercentMax, yellow_slider_, yellow_spin_, changed);
    AddRow(tab, "K", "cmykKey", 0, kPercentMax, key_slider_, key_spin_, changed);
}

void ColorSlidersWidget::SetupGrayTab(QWidget* tab) {
    AddTabLayout(tab);
    AddRow(tab, "W", "gray", 0, kChannelMax, gray_slider_, gray_spin_, &ColorSlidersWidget::OnGraySliderChanged);
    static_cast<QVBoxLayout*>(tab->layout())->addStretch();   // a linha única fica no alto da aba
    gray_slider_->setToolTip(tr("Do preto ao branco"));
    gray_slider_->SetStops({{0, QColor(Qt::black)}, {1, QColor(Qt::white)}});
}

void ColorSlidersWidget::SetColor(Color32 color) {
    if (color == current_color_) {
        return;
    }
    current_color_ = color;
    UpdateUiFromColor();
}

void ColorSlidersWidget::UpdateRgbSlidersFromColor() {
    r_slider_->setValue(current_color_.r);
    g_slider_->setValue(current_color_.g);
    b_slider_->setValue(current_color_.b);
}

void ColorSlidersWidget::UpdateHsvSlidersFromColor() {
    const QColor qcol(current_color_.r, current_color_.g, current_color_.b);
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

void ColorSlidersWidget::UpdateLabSlidersFromColor() {
    const LabColor lab = LabFromColor(current_color_);
    lab_l_slider_->setValue(static_cast<int>(std::lround(lab.l)));
    lab_a_slider_->setValue(static_cast<int>(std::lround(lab.a)));
    lab_b_slider_->setValue(static_cast<int>(std::lround(lab.b)));
}

void ColorSlidersWidget::UpdateCmykSlidersFromColor() {
    const int brightest = std::max({current_color_.r, current_color_.g, current_color_.b});
    key_slider_->setValue(RoundedPercent(kChannelMax - brightest, kChannelMax));
    if (brightest == 0) {
        return;   // preto: as outras três tintas não mudam a cor, ficam onde estavam
    }
    cyan_slider_->setValue(RoundedPercent(brightest - current_color_.r, brightest));
    magenta_slider_->setValue(RoundedPercent(brightest - current_color_.g, brightest));
    yellow_slider_->setValue(RoundedPercent(brightest - current_color_.b, brightest));
}

void ColorSlidersWidget::UpdateGraySliderFromColor() {
    gray_slider_->setValue(static_cast<int>(
        std::lround(BlendMath::Luma(current_color_.r, current_color_.g, current_color_.b))));
}

void ColorSlidersWidget::UpdateUiFromColor(Tab source) {
    updating_ = true;
    if (source != Tab::Rgb) {
        UpdateRgbSlidersFromColor();
    }
    if (source != Tab::Hsv) {
        UpdateHsvSlidersFromColor();
    }
    if (source != Tab::Lab) {
        UpdateLabSlidersFromColor();
    }
    if (source != Tab::Cmyk) {
        UpdateCmykSlidersFromColor();
    }
    if (source != Tab::Gray) {
        UpdateGraySliderFromColor();
    }
    updating_ = false;
    UpdateBarColors();
}

void ColorSlidersWidget::UpdateBarColors() {
    // Entre as duas pontas a cor anda em linha reta no RGB (menos no Lab), tanto nos canais quanto em S e V.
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
    const LabColor lab{static_cast<double>(lab_l_slider_->value()), static_cast<double>(lab_a_slider_->value()),
                       static_cast<double>(lab_b_slider_->value())};
    lab_l_slider_->SetStops(LabStops(lab, &LabColor::l, 0, kPercentMax));
    lab_a_slider_->SetStops(LabStops(lab, &LabColor::a, kLabAxisMin, kLabAxisMax));
    lab_b_slider_->SetStops(LabStops(lab, &LabColor::b, kLabAxisMin, kLabAxisMax));
    const int c = cyan_slider_->value();
    const int m = magenta_slider_->value();
    const int y = yellow_slider_->value();
    const int k = key_slider_->value();
    cyan_slider_->SetStops({{0, CmykColor(0, m, y, k)}, {1, CmykColor(kPercentMax, m, y, k)}});
    magenta_slider_->SetStops({{0, CmykColor(c, 0, y, k)}, {1, CmykColor(c, kPercentMax, y, k)}});
    yellow_slider_->SetStops({{0, CmykColor(c, m, 0, k)}, {1, CmykColor(c, m, kPercentMax, k)}});
    key_slider_->SetStops({{0, CmykColor(c, m, y, 0)}, {1, QColor(Qt::black)}});
}

void ColorSlidersWidget::ApplyColorFrom(Tab source, Color32 color) {
    current_color_ = color;
    UpdateUiFromColor(source);
    emit colorChanged(current_color_);
}

void ColorSlidersWidget::OnRgbSlidersChanged() {
    if (updating_) {
        return;
    }
    ApplyColorFrom(Tab::Rgb, Color32(r_slider_->value(), g_slider_->value(), b_slider_->value(), kChannelMax));
}

void ColorSlidersWidget::OnHsvSlidersChanged() {
    if (updating_) {
        return;
    }
    // Recalcular H e S a partir da cor os faria pular (cor sem matiz) ou tremer (arredondamento em
    // 8 bits); o que a pessoa pôs vale também para depois, quando a cor não define o valor.
    kept_hue_ = h_slider_->value();
    kept_saturation_ = s_slider_->value();
    const QColor qcol = HsvColor(kept_hue_, kept_saturation_, v_slider_->value());
    ApplyColorFrom(Tab::Hsv, Color32(qcol.red(), qcol.green(), qcol.blue(), kChannelMax));
}

void ColorSlidersWidget::OnLabSlidersChanged() {
    if (updating_) {
        return;
    }
    ApplyColorFrom(Tab::Lab, ColorFromLab({static_cast<double>(lab_l_slider_->value()),
                                           static_cast<double>(lab_a_slider_->value()),
                                           static_cast<double>(lab_b_slider_->value())}));
}

void ColorSlidersWidget::OnCmykSlidersChanged() {
    if (updating_) {
        return;
    }
    const QColor qcol = CmykColor(cyan_slider_->value(), magenta_slider_->value(), yellow_slider_->value(),
                                  key_slider_->value());
    ApplyColorFrom(Tab::Cmyk, Color32(qcol.red(), qcol.green(), qcol.blue(), kChannelMax));
}

void ColorSlidersWidget::OnGraySliderChanged() {
    if (updating_) {
        return;
    }
    const int gray = gray_slider_->value();
    ApplyColorFrom(Tab::Gray, Color32(gray, gray, gray, kChannelMax));
}

} // namespace Draw
