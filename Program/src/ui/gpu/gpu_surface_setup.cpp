#include "gpu_surface_setup.hpp"

#include "gpu_devices.hpp"
#include "gpu_status.hpp"
#include "../workspace/user_settings_store.hpp"

#include <QtGui/qtguiglobal.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#if QT_CONFIG(opengl)
#include "gpu_context.hpp"
#include <QSurfaceFormat>
#endif

namespace Draw::Gpu {

namespace {

// As preferências gravadas, ou os padrões. O Qt ainda não sabe o nome do programa (vem do QApplication,
// a partir do argv[0]) e a pasta de dados depende dele: o nome entra só durante a consulta.
UserSettings StoredSettings(int argc, char** argv) {
    UserSettings settings;
    if (argc < 1) {
        return settings;
    }
    const QFileInfo program(QString::fromLocal8Bit(argv[0]));
#ifdef Q_OS_WIN
    const QString name = program.completeBaseName();
#else
    const QString name = program.fileName();
#endif
    QCoreApplication::setApplicationName(name);
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QCoreApplication::setApplicationName(QString());
    const QString path = QDir(folder).filePath(QString::fromUtf8(kUserSettingsFileName));
    if (!QFile::exists(path) || !UserSettingsIO::Load(path.toStdString(), settings)) {
        return UserSettings{};
    }
    return settings;
}

} // namespace

void PrepareSurfaceBeforeApplication(int argc, char** argv) {
    const UserSettings settings = StoredSettings(argc, argv);
    if (!settings.display.gpu_view && !Settings::ViewEnabled()) {
        return;
    }
    // O contexto dividido nasce com o QApplication: a placa tem de estar escolhida antes.
    ApplyDevicePreference(QString::fromStdString(settings.gpu_device.device_id));
    RequestSharedContexts();
}

void RequestSharedContexts() {
#if QT_CONFIG(opengl)
    QSurfaceFormat format = Context::Format();
    // Não esperar o monitor ao apresentar: a pincelada pinta e apresenta na mesma thread.
    format.setSwapInterval(0);
    QSurfaceFormat::setDefaultFormat(format);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#endif
}

} // namespace Draw::Gpu
