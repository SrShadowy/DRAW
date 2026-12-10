#include "slider_field.hpp"

namespace Draw::ThemeFields {

QString BuildSliderStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sl = spec.metrics.slider;
    const auto& sh = spec.metrics.shape;

    const QString groove_sub = QString(
        "/* Sliders */\n"
        "QSlider::groove:horizontal {\n"
        "    height: %1px;\n"
        "    background: %2;\n"
        "    border-radius: %3px;\n"
        "}\n"
        "QSlider::sub-page:horizontal {\n"
        "    background: %4;\n"
        "    border-radius: %3px;\n"
        "}\n"
    ).arg(QString::number(sl.groove_height_px),
          c.border.control,
          QString::number(sl.groove_radius_px),
          c.brand.primary);

    const QString handle_rules = QString(
        "QSlider::handle:horizontal {\n"
        "    width: %1px;\n"
        "    height: %1px;\n"
        "    margin: %2px 0;\n"
        "    border-radius: %3px;\n"
        "    background: %4;\n"
        "    border: %5px solid %6;\n"
        "}\n"
        "QSlider::handle:horizontal:hover {\n"
        "    background: %7;\n"
        "    border-color: %8;\n"
        "}\n"
    ).arg(QString::number(sl.handle_size_px),
          QString::number(sl.handle_margin_v_px),
          QString::number(sl.handle_radius_px),
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.brand.primary,
          c.text.on_accent,
          c.brand.primary_hover);

    return groove_sub + handle_rules;
}

QString BuildFilterSliderStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sl = spec.metrics.slider;

    return QString(
        "QSlider::groove:horizontal {\n"
        "    height: %1px;\n"
        "    background: %2;\n"
        "    border-radius: %3px;\n"
        "}\n"
        "QSlider::sub-page:horizontal {\n"
        "    background: %4;\n"
        "    border-radius: %3px;\n"
        "}\n"
        "QSlider::handle:horizontal {\n"
        "    width: %5px;\n"
        "    margin-top: %6px;\n"
        "    margin-bottom: %6px;\n"
        "    background: %7;\n"
        "    border-radius: %8px;\n"
        "}\n"
    ).arg(QString::number(sl.groove_height_px),
          c.border.control,
          QString::number(sl.groove_radius_px),
          c.brand.primary_action_hover,
          QString::number(sl.filter_handle_size_px),
          QString::number(sl.filter_handle_margin_v_px),
          c.text.primary,
          QString::number(sl.filter_handle_radius_px));
}

} // namespace Draw::ThemeFields
