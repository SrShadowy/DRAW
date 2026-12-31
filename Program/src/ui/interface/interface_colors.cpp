#include "interface_colors.hpp"

#include "../../core/base/logger.hpp"
#include "../theme/theme.hpp"
#include "../theme/theme_storage.hpp"
#include "interface_choice.hpp"
#include "theme_shades.hpp"
#include <optional>
#include <utility>

namespace Draw::Zones {

namespace {

// Cheio só enquanto as cores da interface estão na tela.
std::optional<ThemeSpec>& WaitingTheme() {
    static std::optional<ThemeSpec> theme;
    return theme;
}

void Switch(const ThemeSpec& theme) {
    if (!SameTheme(theme, Theme::Active())) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
    }
}

void ReturnToOwnTheme() {
    if (const std::optional<ThemeSpec> own = std::exchange(WaitingTheme(), std::nullopt)) {
        Switch(*own);
    }
}

} // namespace

ThemeSpec OwnTheme() {
    return WaitingTheme().value_or(Theme::Active());
}

void KeepOwnTheme(const ThemeSpec& theme) {
    WaitingTheme() = theme;
}

void ChooseOwnTheme(const ThemeSpec& theme) {
    QString error;
    if (!RememberInterfaceColors(false, &error)) {
        LOG_WARN("Interface", "As cores da interface voltam na próxima abertura. {}", error.toStdString());
    }
    KeepOwnTheme(theme);
    ReturnToOwnTheme();
}

void ApplyColorsOf(const InterfaceSpec& spec) {
    if (!UsesInterfaceColors()) {
        ReturnToOwnTheme();
        return;
    }
    KeepOwnTheme(OwnTheme());
    Switch(BuildTheme(spec.theme));
}

void ApplyColorsOf(const QString& request) {
    if (const std::optional<InterfaceSpec> spec = FindInterface(request); spec && HasMenu(*spec)) {   // sem menu ela não é montada
        ApplyColorsOf(*spec);
    } else {
        ReturnToOwnTheme();
    }
}

} // namespace Draw::Zones
