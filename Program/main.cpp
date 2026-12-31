#include "src/ui/main_window/startmain.h"
#include "src/cli/app_cli_runner.hpp"
#include "src/ui/common/app_appearance.hpp"
#include "src/ui/common/app_language.hpp"
#include "src/ui/common/session_marker.hpp"
#include "src/ui/creator/creator_program.hpp"
#include "src/ui/interface/interface_colors.hpp"
#include "src/ui/interface/interface_startup.hpp"
#include "src/ui/gpu/gpu_surface_setup.hpp"
#include "src/ui/document/document_controller.hpp"
#include "src/ui/qt_bridge/qt_logger_bridge.hpp"
#include "src/ui/qt_bridge/qt_raster_codec.hpp"
#include "src/ui/qt_bridge/brush_tip_qt_adapter.hpp"
#include "src/ui/theme/theme_storage.hpp"
#include "src/ui/welcome/first_opening.hpp"
#include "src/brush/brush_manager.hpp"
#include "src/brush/brush_tip.hpp"
#include "src/core/base/crash_log.hpp"
#include "src/core/base/logger.hpp"
#include "src/core/base/memory_reserve.hpp"
#include "src/net/coop_protocol.hpp"
#include "src/ui/common/ui_text.hpp"
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

namespace {

void NotifyThemeSyntaxWarningIfNeeded(StartMain& window, const Draw::ThemeLoadResult& result) {
    if (result.ok || !result.file_existed) {
        return;
    }
    QTimer::singleShot(0, &window, [&window, result]() {
        const QString msg = Draw::UiText::tr("Não foi possível carregar o arquivo de tema:\n%1\n\n%2\n\n"
            "As alterações inválidas foram ignoradas e o tema padrão foi mantido.")
            .arg(result.file_path, result.FormattedSummary());
        QMessageBox::warning(&window, Draw::UiText::tr("Erro de Sintaxe no Tema (.theme)"), msg);
    });
}

void OpenInitialDocumentIfPresent(StartMain& window, const std::string& open_doc_path) {
    if (open_doc_path.empty()) {
        return;
    }
    const QString qpath = QString::fromStdString(open_doc_path);
    if (QFile::exists(qpath)) {
        LOG_INFO("App", "Carregando documento via argumento: {}", open_doc_path);
        Draw::DocumentController::OpenFilePath(window, qpath);
    } else {
        LOG_WARN("App", "Arquivo passado por linha de comando não foi encontrado: {}", open_doc_path);
    }
}

// A queda que não deixou registro (o driver encerrou o programa, por exemplo) é notada na abertura
// seguinte, e o log dela fica guardado à parte.
void ReportCrashedSession(Draw::SessionMarker& session) {
    const Draw::Logger& logger = Draw::Logger::Instance();
    const QString folder = QFileInfo(QString::fromStdString(logger.GetLogFilePath())).path();
    if (!session.Begin(folder)) {
        return;
    }
    const QString kept = Draw::KeepCrashedLog(QString::fromStdString(logger.GetPreviousLogFilePath()));
    LOG_WARN("App", "A sessão anterior não terminou direito (queda, programa encerrado por fora ou "
                    "computador desligado). O log dela: {}",
             kept.isEmpty() ? "não encontrado" : kept.toStdString());
}

} // namespace

int main(int argc, char *argv[])
{
    Draw::Gpu::PrepareSurfaceBeforeApplication(argc, argv);   // F64b: só vale antes do QApplication
    QApplication a(argc, argv);
    QApplication::setApplicationVersion(QString::fromLatin1(DRAW_APP_VERSION));
    if (Draw::Creator::Asked(QApplication::arguments())) {
        return Draw::Creator::Run(QApplication::arguments());
    }
    Draw::InstallAppAppearance();
    Draw::InstallSavedUiLanguage();

    Draw::QtLoggerBridge::Install();
    Draw::InstallCrashLog(Draw::Logger::Instance().GetLogFilePath());
    Draw::BrushManager::SetConfigDirectory(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString());
    Draw::BrushTip::SetImageFileLoader(&Draw::BrushTipFromImageFile);
    Draw::RegisterQtRasterCodec();
    LOG_INFO("App", "=== DRAW v{} Inicializado ===", DRAW_APP_VERSION);
    LOG_INFO("App", "Sistema: {} | Qt Versão: {}",
             QSysInfo::prettyProductName().toStdString(),
             QT_VERSION_STR);
    LOG_INFO("App", "Arquivo de Log: {}", Draw::Logger::Instance().GetLogFilePath());

    const Draw::CliOptions opts = Draw::ParseCliOptions(argc, argv);
    int headless_code = 0;
    if (Draw::TryRunHeadlessCli(opts, headless_code)) {
        Draw::Logger::Instance().Shutdown();
        return headless_code;
    }

    Draw::SessionMarker session;
    ReportCrashedSession(session);

    if (!Draw::MemoryReserve::Arm()) {
        LOG_WARN("Memória", "sem espaço para a reserva de memória; uma falta no meio do traço encerra o programa");
    }

    const Draw::ThemeLoadResult theme_result = Draw::ThemeStorage::LoadOrCreateActive();

    if (opts.record_path.empty()) {
        Draw::Welcome::RunOnFirstOpening();
    }

    Draw::Zones::ApplyColorsOf(Draw::Zones::RequestedInterface());   // antes da janela, para ela já nascer nas cores
    StartMain w;
    if (!opts.record_path.empty() && w.GetCanvasWidget()) {
        w.GetCanvasWidget()->SetRecordFilePath(opts.record_path);
        LOG_INFO("Record", "Sessão de entrada sendo gravada em: {}", opts.record_path);
    }
    // Desligamento do Windows com o DRAW aberto: o processo é encerrado logo depois deste sinal, sem
    // passar pelo fim do main. Sem isto, a próxima abertura acusaria uma queda.
    QObject::connect(&a, &QCoreApplication::aboutToQuit, &w, [&]() {
        if (w.SessionOver()) {
            LOG_INFO("App", "Encerrado junto com a sessão do sistema");
            session.End();
            Draw::Logger::Instance().Flush();
        }
    });
    Draw::Zones::InstallInterface(w, Draw::Zones::RequestedInterface());   // sem pedido, não faz nada
    w.show();
    Draw::RearmCrashLog();   // a janela já carregou o driver da placa e o estilo

    NotifyThemeSyntaxWarningIfNeeded(w, theme_result);
    OpenInitialDocumentIfPresent(w, opts.open_doc_path);

    const int result = a.exec();

    LOG_INFO("App", "Encerrando DRAW com código {}", result);
    session.End();
    Draw::Logger::Instance().Shutdown();

    return result;
}
