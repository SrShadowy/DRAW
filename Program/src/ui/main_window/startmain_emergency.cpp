// StartMain — o que não espera: o sistema encerrando a sessão com desenho aberto e a falta de memória.

#include "startmain.h"
#include "../canvas/canvas_pointer_handler.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../common/shutdown_hold.hpp"
#include "../common/ui_text.hpp"
#include "../document/history_panel_widget.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "../../core/base/logger.hpp"
#include "../../core/base/memory_reserve.hpp"
#include "../../core/tiles/tile.hpp"

#include <QApplication>
#include <QMessageBox>
#include <QTimer>

void StartMain::ConnectSessionEnd() {
    // Direta: o Windows espera a resposta dentro deste aviso e depois encerra o processo.
    connect(qApp, &QGuiApplication::commitDataRequest, this,
            [this](QSessionManager&) { SaveBeforeSessionEnds(); }, Qt::DirectConnection);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { session_over_ = session_ending_; },
            Qt::DirectConnection);
}

void StartMain::SaveBeforeSessionEnds() {
    // Sem perguntar nada: uma pergunta aqui prenderia o desligamento ou morreria sem resposta. O que
    // não foi salvo vira cópia de recuperação, oferecida na próxima abertura.
    LOG_INFO("App", "O sistema está encerrando a sessão: guardando os desenhos abertos");
    session_ending_ = true;
    const Draw::ShutdownHold hold(*this, Draw::UiText::tr("O DRAW está guardando os desenhos abertos."));
    if (canvas_widget_) {
        Draw::CanvasPointerHandler::EndStrokeNow(*canvas_widget_);
        Draw::CanvasStrokeHandler::SettleAllStrokes(*canvas_widget_);
    }
    // Uma cópia em andamento é de antes: espera, e a de agora vai por cima dela.
    autosave_manager_.FinishPendingSnapshots();
    RunAutosave();
    autosave_manager_.FinishPendingSnapshots();
    layout_store_.SaveLayoutNow(Draw::WindowLayoutBuilder::CaptureSnapshot(*this));
    layout_store_.FlushAll();
    Draw::Logger::Instance().Flush();
}

void StartMain::CheckMemory() {
    if (memory_release_pending_ || !Draw::MemoryReserve::IsSpent() || Draw::MemoryReserve::Arm()) {
        return;
    }
    // Fora daqui: quem avisou da mudança ainda está usando o histórico.
    memory_release_pending_ = true;
    QTimer::singleShot(0, this, &StartMain::OnMemoryLow);
}

void StartMain::OnMemoryLow() {
    memory_release_pending_ = false;
    Draw::Tile::ReleasePooledBuffers();
    // Metade do histórico de cada documento; se a reserva ainda não voltar, só o último passo fica.
    for (const DocInfo& doc : docs_) {
        doc.history->ReleaseMemory(doc.history->CurrentMemoryBytes() / 2);
    }
    if (!Draw::MemoryReserve::Arm()) {
        for (const DocInfo& doc : docs_) {
            doc.history->ReleaseMemory(0);
        }
    }
    const bool recovered = Draw::MemoryReserve::Arm();
    LOG_WARN("Memória", "o histórico foi encolhido por falta de memória; a reserva {}",
             recovered ? "voltou" : "não voltou");
    history_panel_widget_->ScheduleRefresh();
    if (memory_warning_) {
        return;   // o aviso anterior ainda está na tela
    }
    memory_warning_ = new QMessageBox(
        QMessageBox::Warning, Draw::UiText::tr("Pouca memória"),
        Draw::UiText::tr("A memória do computador está acabando. Os passos mais antigos do desfazer foram "
                         "descartados para o DRAW continuar aberto.\n\nSalve o desenho e feche outros "
                         "programas ou documentos."),
        QMessageBox::Ok, this);
    memory_warning_->setAttribute(Qt::WA_DeleteOnClose);
    memory_warning_->open();
}
