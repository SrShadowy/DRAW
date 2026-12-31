#include "theme_shades.hpp"

#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme_storage.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <functional>
#include <tuple>

namespace Draw::Zones {

namespace {

constexpr char kDark[] = "escuro";
constexpr char kLight[] = "claro";
constexpr double kGraphiteWindowLightness = 0.13;
constexpr double kReadable = 4.5;
constexpr double kLightnessStep = 0.02;

QColor Hsl(double hue, double saturation, double lightness) {
    return QColor::fromHslF(static_cast<float>(std::max(0.0, hue)), static_cast<float>(std::clamp(saturation, 0.0, 1.0)),
                            static_cast<float>(std::clamp(lightness, 0.0, 1.0)));
}

// Fundo e borda: no claro, invertidos; no escuro, só deslocados. Os dois ganham o tom do tema.
QColor ShadeSurface(const QColor& from, const ThemePreset& preset) {
    const double l = double(from.lightnessF());
    const double base = double(preset.background.lightnessF());
    const double moved = preset.light ? base - (l - kGraphiteWindowLightness) * 0.75
                                      : base + (l - kGraphiteWindowLightness);
    return Hsl(double(preset.background.hslHueF()), double(preset.background.hslSaturationF()), moved);
}

QColor ShadeText(const QColor& from, const ThemePreset& preset) {
    const double l = preset.light ? std::min(0.60, 1.0 - double(from.lightnessF())) : std::min(1.0, double(from.lightnessF()) + 0.04);
    return Hsl(double(preset.background.hslHueF()), double(preset.background.hslSaturationF()) * 0.5, l);
}

// Cor com sentido próprio (verde de confirmar, vermelho de apagar): muda só o quanto é clara.
QColor ShadeMeaning(const QString& key, const QColor& from, const ThemePreset& preset) {
    const bool background = key.contains("_bg") || key.contains("idle") || key.contains("cell") || key.contains("scrollbar");
    if (!preset.light) {
        return from;
    }
    return background ? Hsl(double(from.hslHueF()), double(from.hslSaturationF()), 1.0 - double(from.lightnessF()) * 0.6)
                      : Hsl(double(from.hslHueF()), double(from.hslSaturationF()), std::min(double(from.lightnessF()), 0.36));
}

// Amarelo e outras claras: o texto por cima vira escuro, e a cor fica como a pessoa escolheu.
bool WantsDarkText(const QColor& accent) {
    return Contrast(accent, Qt::black) > 3 * Contrast(accent, Qt::white);
}

// Texto branco vai por cima dos botões de ação: escurece até dar para ler.
QColor ForWhiteText(QColor color) {
    while (Contrast(color, Qt::white) < kReadable && double(color.lightnessF()) > kLightnessStep) {
        color = Hsl(double(color.hslHueF()), double(color.hslSaturationF()), double(color.lightnessF()) - kLightnessStep);
    }
    return color;
}

QColor ShadeBrand(const QString& key, const QColor& from, const QColor& accent, bool light) {
    if (key.startsWith("secondary")) {
        return from;
    }
    const double hue = double(accent.hslHueF());
    const double saturation = double(accent.hslSaturationF());
    if (key.contains("action")) {
        if (WantsDarkText(accent)) {
            return accent;
        }
        const double lift = key.endsWith("hover") ? 0.06 : key.endsWith("pressed") ? -0.06 : 0.0;
        return ForWhiteText(Hsl(hue, saturation, double(accent.lightnessF()) + lift));
    }
    if (key.contains("_bg") || key.contains("selected")) {
        return Hsl(hue, saturation * 0.5, light ? 0.88 : 0.24);
    }
    if (key.contains("soft_text")) {
        return Hsl(hue, saturation * 0.6, light ? 0.22 : 0.90);
    }
    return Hsl(hue, saturation, light ? std::min(0.45, double(accent.lightnessF())) : std::max(0.58, double(accent.lightnessF())));
}

QJsonObject ShadeGroup(QJsonObject group, const std::function<QColor(const QString&, const QColor&)>& shade) {
    for (auto it = group.begin(); it != group.end(); ++it) {
        const QColor color(it.value().toString());
        if (color.isValid()) {   // o "rgba(...)" da janela solta fica para depois
            it.value() = shade(it.key(), color).name(QColor::HexRgb).toUpper();
        }
    }
    return group;
}

void ScaleMetrics(QJsonObject& object, const ThemeChoice& choice) {
    constexpr double kWhole = 100.0;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isObject()) {
            QJsonObject inner = it.value().toObject();
            ScaleMetrics(inner, choice);
            it.value() = inner;
        } else if (it.value().isDouble()) {
            const bool radius = it.key().contains("radius");
            const bool font = it.key().contains("font");
            const double percent = radius ? choice.radius_percent : font ? choice.font_percent : kWhole;
            const double scaled = it.value().toDouble() * percent / kWhole;
            const bool points = it.key().endsWith("_pt");
            if (radius || font) {
                it.value() = points ? scaled : static_cast<double>(std::lround(scaled));
            }
        }
    }
}

} // namespace

const ThemePreset& FindPreset(const QString& key) {
    const auto& all = ThemePresetList();
    const auto found = std::find_if(all.begin(), all.end(), [&](const ThemePreset& p) { return key == p.key; });
    return found == all.end() ? all.front() : *found;
}

const std::vector<ThemePreset>& ThemePresetList() {
    static const std::vector<ThemePreset> all{
        {"grafite", QT_TRANSLATE_NOOP("Draw::UiText", "Soft Graphite"), false, QColor(), QColor()},
        {kDark, QT_TRANSLATE_NOOP("Draw::UiText", "Escuro"), false, QColor("#1B1C1F"), QColor("#4669F0")},
        {"noite", QT_TRANSLATE_NOOP("Draw::UiText", "Meia-noite"), false, QColor("#0F1626"), QColor("#5B7CFA")},
        {kLight, QT_TRANSLATE_NOOP("Draw::UiText", "Claro"), true, QColor("#F5F6F8"), QColor("#3557E0")},
        {"papel", QT_TRANSLATE_NOOP("Draw::UiText", "Papel"), true, QColor("#F7F1E6"), QColor("#A34A16")},
        {"contraste", QT_TRANSLATE_NOOP("Draw::UiText", "Alto contraste"), false, QColor("#0A0A0B"), QColor("#FFD400")},
    };
    return all;
}

Draw::ThemeSpec BuildTheme(const ThemeChoice& choice) {
    // Escuro e Claro são os temas do DRAW, iguais aos das Preferências, até a pessoa escolher outro fundo.
    const bool own_background = QColor(choice.background).isValid();
    const bool ready = !own_background && (choice.preset == QLatin1String(kDark) || choice.preset == QLatin1String(kLight));
    Draw::ThemeSpec spec = !ready                                  ? Draw::ThemePresets::SoftGraphite()
                           : choice.preset == QLatin1String(kDark) ? Draw::ThemePresets::DrawDark()
                                                                   : Draw::ThemePresets::DrawLight();
    if (!choice.custom.isEmpty()) {
        Draw::ThemeSpec own;
        if (Draw::ThemeStorage::Parse(choice.custom, own).ok) {
            return own;
        }
    }
    ThemePreset preset = FindPreset(choice.preset);
    if (own_background) {
        preset.background = QColor(choice.background);
        preset.light = preset.background.lightnessF() > 0.5;
    }
    QJsonObject root = QJsonDocument::fromJson(Draw::ThemeStorage::Serialize(spec)).object();
    QJsonObject colors = root["colors"].toObject();
    if (preset.background.isValid() && !ready) {
        const auto surface = [&](const QString&, const QColor& c) { return ShadeSurface(c, preset); };
        QJsonObject surfaces = ShadeGroup(colors["surface"].toObject(), surface);
        QColor overlay(surfaces["window"].toString());
        surfaces["overlay_rgba"] = QStringLiteral("rgba(%1, %2, %3, 232)")
                                       .arg(overlay.red()).arg(overlay.green()).arg(overlay.blue());
        colors["surface"] = surfaces;
        colors["border"] = ShadeGroup(colors["border"].toObject(), surface);
        colors["text"] = ShadeGroup(colors["text"].toObject(), [&](const QString& key, const QColor& c) {
            return key == "on_accent" ? c : ShadeText(c, preset);
        });
        colors["semantic"] = ShadeGroup(colors["semantic"].toObject(), [&](const QString& key, const QColor& c) {
            return ShadeMeaning(key, c, preset);
        });
    }
    const QColor accent = !choice.accent.isEmpty() ? QColor(choice.accent) : ready ? QColor() : preset.accent;
    if (accent.isValid()) {
        colors["brand"] = ShadeGroup(colors["brand"].toObject(), [&](const QString& key, const QColor& c) {
            return ShadeBrand(key, c, accent, preset.light);
        });
        if (WantsDarkText(accent)) {
            QJsonObject text = colors["text"].toObject();
            text["on_accent"] = QStringLiteral("#17181A");
            colors["text"] = text;
        }
    }
    root["colors"] = colors;
    QJsonObject metrics = root["metrics"].toObject();
    ScaleMetrics(metrics, choice);
    root["metrics"] = metrics;
    Draw::ThemeSpec shaded;
    const bool ok = Draw::ThemeStorage::Parse(QJsonDocument(root).toJson(), shaded).ok;
    return ok ? shaded : spec;
}

double Contrast(const QColor& a, const QColor& b) {
    const auto luminance = [](const QColor& c) {
        const auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::vector<WeakText> FindWeakText(const Draw::ThemeSpec& theme) {
    const auto& c = theme.colors;
    const std::vector<std::tuple<const char*, QString, QString>> pairs{
        {QT_TRANSLATE_NOOP("Draw::UiText", "textos nos painéis"), c.text.primary, c.surface.panel},
        {QT_TRANSLATE_NOOP("Draw::UiText", "textos nos botões"), c.text.primary, c.surface.control},
        {QT_TRANSLATE_NOOP("Draw::UiText", "textos de apoio"), c.text.secondary, c.surface.panel},
        {QT_TRANSLATE_NOOP("Draw::UiText", "nomes dos menus"), c.text.menu_bar, c.surface.window},
        {QT_TRANSLATE_NOOP("Draw::UiText", "texto do que está escolhido"), c.brand.primary_soft_text, c.brand.primary_soft_bg},
        {QT_TRANSLATE_NOOP("Draw::UiText", "item escolhido nos menus"), Draw::LiveTheme::TextOnSoftFill(theme), c.brand.primary_menu_selected},
        {QT_TRANSLATE_NOOP("Draw::UiText", "item escolhido nas listas"), Draw::LiveTheme::TextOnSoftFill(theme), c.brand.primary_soft_bg},
        {QT_TRANSLATE_NOOP("Draw::UiText", "pincel escolhido"), Draw::LiveTheme::TextOnSoftFill(theme), c.semantic.raster_active_bg},
        {QT_TRANSLATE_NOOP("Draw::UiText", "botão de ação"), c.text.on_accent, c.brand.primary_action},
    };
    std::vector<WeakText> weak;
    for (const auto& [where, ink, background] : pairs) {
        const double contrast = Contrast(QColor(ink), QColor(background));
        if (contrast < kReadable) {
            weak.push_back({UiText::tr(where), contrast});
        }
    }
    return weak;
}

} // namespace Draw::Zones
