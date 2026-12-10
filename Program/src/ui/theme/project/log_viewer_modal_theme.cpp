#include "log_viewer_modal_theme.hpp"

namespace Draw::ThemeProject::LogViewerModalTheme {

QString BuildDialogStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& b = spec.metrics.button;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString dialog_rule = QString(
        "QDialog {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    font-family: %3;\n"
        "}\n"
    ).arg(c.surface.modal, c.text.primary, ty.ui_font_family);

    const QString console_rule = QString(
        "QPlainTextEdit {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    font-family: %6;\n"
        "    font-size: %7px;\n"
        "    padding: %8px;\n"
        "}\n"
    ).arg(c.surface.deep,
          c.text.secondary,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_lg_px),
          ty.mono_font_family,
          QString::number(ty.base_font_px),
          QString::number(in.editor_pad_px));

    const QString filter_inputs = QString(
        "QComboBox, QLineEdit {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-size: %8px;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_md_px),
          QString::number(in.line_pad_v_px),
          QString::number(in.line_pad_h_px),
          QString::number(ty.base_font_px));

    const QString action_button_base = QString(
        "QPushButton {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-size: %8px;\n"
        "    font-weight: bold;\n"
        "}\n"
    ).arg(c.surface.control,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_md_px),
          QString::number(b.filter_pad_v_px),
          QString::number(b.filter_pad_h_px),
          QString::number(ty.base_font_px));

    const QString action_button_states = QString(
        "QPushButton:hover {\n"
        "    background-color: %1;\n"
        "    border-color: %2;\n"
        "}\n"
        "QPushButton:pressed {\n"
        "    background-color: %3;\n"
        "}\n"
    ).arg(c.surface.control_hover,
          c.semantic.accent_info,
          c.surface.elevated);

    return dialog_rule + console_rule + filter_inputs + action_button_base + action_button_states;
}

void Apply(QDialog* dialog, const ThemeSpec& spec) {
    if (dialog) {
        dialog->setStyleSheet(BuildDialogStyle(spec));
    }
}

QString PathLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("color: %1; font-size: %2px;")
        .arg(c.text.muted, QString::number(ty.small_font_px));
}

} // namespace Draw::ThemeProject::LogViewerModalTheme
