#include "theme_switch.hpp"

#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme_storage.hpp"
#include "interface_colors.hpp"
#include "piece_icons.hpp"
#include <QDir>
#include <QFileInfo>
#include <QToolTip>

namespace Draw::Zones {

namespace {

constexpr char kLightFile[] = "draw-claro.theme";
constexpr char kDarkFile[] = "draw-escuro.theme";

// Ao lado do draw.theme, onde quer que ele more neste computador.
QString SidePath(bool light) {
    const QDir folder = QFileInfo(ThemeStorage::DefaultFilePath()).dir();
    return folder.filePath(QLatin1String(light ? kLightFile : kDarkFile));
}

ThemeSpec ThemeOfSide(bool light) {
    const ThemeSpec factory = light ? ThemePresets::DrawLight() : ThemePresets::DrawDark();
    ThemeSpec kept;
    const bool usable = ThemeStorage::LoadFromFile(SidePath(light), kept, factory).ok;
    return usable && LiveTheme::IsLight(kept) == light ? kept : factory;
}

} // namespace

bool SwitchLightDark(QString* error) {
    const bool to_light = !LiveTheme::IsLight();
    const ThemeSpec own = OwnTheme();
    // Com as cores da interface na tela, o tema da pessoa pode já ser o do outro lado.
    const bool own_is_there = LiveTheme::IsLight(own) == to_light;
    if (!own_is_there && !ThemeStorage::SaveToFile(SidePath(!to_light), own, error)) {
        return false;
    }
    const ThemeSpec next = own_is_there ? own : ThemeOfSide(to_light);
    if (!ThemeStorage::SaveToFile(ThemeStorage::DefaultFilePath(), next, error)) {
        return false;
    }
    ChooseOwnTheme(next);
    return true;
}

QToolButton* MakeThemeButton(QWidget* parent) {
    auto* button = new PieceButton(QStringLiteral("tema"), QString(), UiText::tr("Trocar entre tema claro e escuro"), parent);
    // Na volta do laço de eventos: a troca refaz o estilo da janela inteira, o do botão clicado também.
    QObject::connect(button, &QToolButton::clicked, button, [button]() {
        QString error;
        if (!SwitchLightDark(&error)) {
            LOG_WARN("Interface", "Tema não trocado: {}", error.toStdString());
            QToolTip::showText(button->mapToGlobal(button->rect().bottomLeft()), error, button);
        }
    }, Qt::QueuedConnection);
    return button;
}

} // namespace Draw::Zones
