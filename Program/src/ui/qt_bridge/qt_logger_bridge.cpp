#include "qt_logger_bridge.hpp"
#include "../../core/base/logger.hpp"

#include <QDir>
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>
#include <cstring>

namespace Draw {

namespace {

void QtMessageHandlerWrapper(QtMsgType type, const QMessageLogContext& context, const QString& msg) {
    LogLevel level = LogLevel::Info;
    switch (type) {
        case QtDebugMsg:    level = LogLevel::Debug; break;
        case QtInfoMsg:     level = LogLevel::Info; break;
        case QtWarningMsg:  level = LogLevel::Warning; break;
        case QtCriticalMsg: level = LogLevel::Error; break;
        case QtFatalMsg:    level = LogLevel::Fatal; break;
    }

    std::string tag = "Qt";
    if (context.category && std::strcmp(context.category, "default") != 0) {
        tag = std::string("Qt.") + context.category;
    }

    Logger::Instance().Log(level, tag, msg.toStdString());
    if (type == QtFatalMsg) {
        Logger::Instance().Flush();   // o Qt encerra o programa ao voltar daqui
    }
}

} // namespace

void QtLoggerBridge::Install() {
    const QString app_data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(app_data + "/logs");
    const std::string log_path = (app_data + "/logs/draw.log").toStdString();
    Logger::Instance().Initialize(log_path);
    qInstallMessageHandler(QtMessageHandlerWrapper);
}

} // namespace Draw
