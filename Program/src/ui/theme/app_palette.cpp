#include "app_palette.hpp"

#include "theme_spec.hpp"
#include "theme_storage.hpp"
#include <QApplication>
#include <QColor>
#include <QPalette>

namespace Draw {

namespace {

void SetInks(QPalette& palette, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                                           QPalette::ToolTipText}) {
        palette.setColor(role, QColor(c.text.primary));
        palette.setColor(QPalette::Disabled, role, QColor(c.text.disabled));
    }
    palette.setColor(QPalette::BrightText, QColor(c.text.bright));
    palette.setColor(QPalette::PlaceholderText, QColor(c.text.muted));
    palette.setColor(QPalette::HighlightedText, QColor(c.text.on_accent));
    palette.setColor(QPalette::Link, QColor(c.semantic.accent_info));
    palette.setColor(QPalette::LinkVisited, QColor(c.brand.secondary_text));
}

QPalette BuildPalette(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    // O Qt tira da primeira cor as sombras dos relevos e o fundo das abas: igual à janela, não destoa.
    QPalette palette{QColor(c.surface.window), QColor(c.surface.window)};
    palette.setColor(QPalette::Base, QColor(c.surface.deep));
    palette.setColor(QPalette::AlternateBase, QColor(c.surface.elevated));
    palette.setColor(QPalette::ToolTipBase, QColor(c.surface.elevated));
    palette.setColor(QPalette::Highlight, QColor(c.brand.primary_action));
    palette.setColor(QPalette::Accent, QColor(c.brand.primary_action));
    SetInks(palette, spec);
    return palette;
}

} // namespace

void AppPalette::ApplyToApplication(const ThemeSpec& spec) {
    if (!qApp) {
        return;
    }
    const bool as_always = SameTheme(spec, ThemePresets::SoftGraphite());
    QApplication::setPalette(as_always ? QPalette() : BuildPalette(spec));
}

} // namespace Draw
