#include "creator_program.hpp"

#include "../../brush/brush_manager.hpp"
#include "../../brush/brush_tip.hpp"
#include "../../core/base/crash_log.hpp"
#include "../../core/base/logger.hpp"
#include "../common/app_appearance.hpp"
#include "../common/app_language.hpp"
#include "../interface/interface_file.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../qt_bridge/qt_logger_bridge.hpp"
#include "../qt_bridge/qt_raster_codec.hpp"
#include "../workspace/user_settings_store.hpp"
#include "creator_link.hpp"
#include "creator_window.hpp"
#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace Draw::Creator {

namespace {

constexpr char kFolderName[] = "criador";
constexpr char kLogName[] = "criador.log";

QString DataFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

// Daqui em diante a pasta de dados é <dados do DRAW>/criador; só as interfaces continuam na do DRAW.
void MoveIntoOwnFolder() {
    Zones::SetInterfacesFolder(Zones::InterfacesFolder());
    const QString own = QDir(DataFolder()).filePath(QLatin1String(kFolderName));
    QApplication::setOrganizationName(QApplication::applicationName());
    QApplication::setApplicationName(QLatin1String(kFolderName));
    QDir().mkpath(own);
    // As configurações antigas de ~/.config são do DRAW: não é o Criador quem as traz para cá.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, own + QStringLiteral("/config"));
    Logger::Instance().Initialize(QDir(own).filePath(QLatin1String(kLogName)).toStdString());
}

// Quem procura atualização é o DRAW.
void TurnOffUpdateCheck() {
    UserSettingsStore store;
    store.Initialize(DataFolder());
    UserSettings settings = store.Settings();
    settings.updates.check_on_startup = false;
    store.SetSettings(settings);
}

QString ValueAfter(const QStringList& arguments, const char* name) {
    const qsizetype at = arguments.indexOf(QLatin1String(name));
    return at < 0 ? QString() : arguments.value(at + 1);
}

} // namespace

bool Asked(const QStringList& arguments) {
    return arguments.contains(QLatin1String(kCreatorArgument));
}

int Run(const QStringList& arguments) {
    InstallSavedUiLanguage();   // o idioma é o do DRAW: lido antes de trocar de pasta
    MoveIntoOwnFolder();
    InstallAppAppearance();
    QtLoggerBridge::Install();
    InstallCrashLog(Logger::Instance().GetLogFilePath());
    BrushManager::SetConfigDirectory(DataFolder().toStdString());
    BrushTip::SetImageFileLoader(&BrushTipFromImageFile);
    RegisterQtRasterCodec();
    TurnOffUpdateCheck();

    int result = 0;
    {
        CreatorWindow window(ValueAfter(arguments, kCreatorArgument));
        DrawLink link(ValueAfter(arguments, kAnswerToArgument));
        QObject::connect(&window, &CreatorWindow::used, &link, &DrawLink::SayUsed);
        QObject::connect(&window, &CreatorWindow::saved, &link, &DrawLink::SaySaved);
        QObject::connect(&link, &DrawLink::showAsked, &window, [&window]() {
            window.raise();
            window.activateWindow();
        });
        window.showMaximized();
        result = QApplication::exec();
    }
    Logger::Instance().Shutdown();
    return result;
}

} // namespace Draw::Creator
