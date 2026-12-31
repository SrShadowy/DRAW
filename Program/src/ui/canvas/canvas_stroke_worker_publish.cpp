// Pincelada em segundo plano (prova de conceito): o caminho de volta do trabalhador para o
// documento e para a tela. Separado de canvas_stroke_worker.cpp (teto G5).
#include "canvas_auto_shape_redraw.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_landing.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_stroke_worker.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/tool_category.hpp"
#include <algorithm>

namespace Draw {

namespace {

// Revelação da tinta na tela: quantos ladrilhos por lote. Devagar de propósito (a janela fica
// leve); um ladrilho que muda de novo enquanto espera é revelado uma vez só.
constexpr size_t kRevealTilesPerTick = 24;

// Troca em `grid` o ladrilho `key` por `tile` (vazio = tira o ladrilho).
void PutTile(SparseGrid& grid, uint64_t key, const TilePtr& tile) {
    const int32_t tx = SparseGrid::KeyToTileX(key);
    const int32_t ty = SparseGrid::KeyToTileY(key);
    grid.RemoveTile(tx, ty);
    if (tile) {
        grid.InsertTile(tx, ty, tile);
    }
}

} // namespace

// Leva para o documento da pincelada os ladrilhos que o trabalhador já pintou (cópias) e, se é
// esse o documento na tela, os põe na fila de revelação. O passo de desfazer só é registrado
// quando o traço termina (ApplyWorkerResult): até lá o documento tem o traço pela metade, como num
// traço pintado na hora.
void CanvasStrokeHandler::ShowWorkerProgress(CanvasWidget& w) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || job->publishing) return;
    // Recolhe sempre, mesmo quando a pincelada já acabou: um lote entregue antes da publicação
    // não pode deixar o aviso preso (o traço seguinte ficaria sem progresso).
    StrokeWorker::ProgressMap painted = job->worker.TakeProgress();
    if (!job->worker.HasPending() || !job->document) return;
    Layer* live = job->document->FindLayerById(job->worker.LayerId());
    if (!live) return;
    const bool on_screen = job->ConcernsShownDocument();
    for (auto& [key, entry] : painted) {
        if (entry.stroke <= job->published_through) {
            continue;   // o resultado desse traço já entrou e é mais novo que este lote
        }
        PutTile(live->Grid(), key, entry.tile);
        job->shown[key] = std::move(entry);
        if (on_screen) {
            job->QueueReveal(key);
        }
    }
    // O lote que chega é a medida de quanto o motor já pintou: se passou do limite, a silhueta
    // do gesto entra agora (e um traço curto nunca chega aqui com tempo bastante).
    if (job->worker.StrokeOpen()) {
        MaybeActivateWorkerPreview(w, *job);
    }
}

// Recompõe na tela os próximos ladrilhos da fila de revelação (`all`: todos de uma vez).
void CanvasStrokeHandler::RevealWorkerTiles(CanvasWidget& w, bool all) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job) return;
    if (job->reveal_for != w.canvas_.get()) {
        job->reveal.clear();   // a tela mudou de documento: a troca já recompôs tudo
        job->reveal_waiting.clear();
    }
    const size_t count = all ? job->reveal.size() : std::min(job->reveal.size(), kRevealTilesPerTick);
    std::vector<std::pair<int32_t, int32_t>> tiles;
    tiles.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const uint64_t key = job->reveal.front();
        job->reveal.pop_front();
        job->reveal_waiting.erase(key);
        tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    if (job->reveal.empty()) {
        job->reveal_timer.stop();
    }
    if (!tiles.empty()) {
        w.MarkTilesDirty(tiles);
        w.update();
    }
}

// Um traço terminou: os ladrilhos finais dele entram no documento da pincelada e viram um passo
// de desfazer no histórico desse documento, esteja ele na tela ou não.
void CanvasStrokeHandler::ApplyWorkerResult(CanvasWidget& w, CanvasStrokeJob& job,
                                            const StrokeWorker::Result& result) {
    const CanvasStrokeJob::StrokeInfo info = job.strokes.front();
    job.strokes.pop_front();
    job.published_through = result.stroke;
    Canvas* document = job.document.get();
    Layer* live = document ? document->FindLayerById(result.layer_id) : nullptr;
    const bool on_screen = job.ConcernsShownDocument();
    if (live) {
        for (const auto& [key, tile] : result.new_tiles) {
            PutTile(live->Grid(), key, tile);
            if (on_screen) {
                job.QueueReveal(key);
            }
        }
        for (const auto& [key, tile] : result.new_wet_tiles) {
            PutTile(live->WetGrid(), key, tile);
        }
        // O relógio de secagem nunca recua (Canvas): o retrato do trabalhador pode ser mais velho
        // que um avanço feito na geração viva enquanto ele pintava.
        document->SetWetClock(std::max(document->WetClock(), result.wet_clock));
        if (!result.old_tiles.empty() || !result.old_wet_tiles.empty()) {
            live->BumpRevision();
            DocumentTransaction tx(*document, *job.history, ToolCategoryShortName(GetToolCategory(info.tool)));
            tx.AdoptOldTiles(live->Id(), result.old_tiles);
            tx.AdoptOldWetTiles(live->Id(), result.old_wet_tiles);
            // O "depois" já está na mão do trabalhador: o histórico divide esses ladrilhos em vez
            // de copiar a grade viva (a próxima escrita nas duas copia antes).
            tx.AdoptNewTiles(live->Id(), result.new_tiles);
            tx.AdoptNewWetTiles(live->Id(), result.new_wet_tiles);
            tx.Commit();
        }
    }
    // O progresso deste traço já está coberto pelo resultado; o de um traço seguinte, que já
    // estava no documento, volta por cima (o passo de desfazer acima foi registrado sem ele).
    for (auto it = job.shown.begin(); it != job.shown.end();) {
        if (it->second.stroke <= result.stroke) {
            it = job.shown.erase(it);
            continue;
        }
        if (live && result.new_tiles.count(it->first) != 0) {
            PutTile(live->Grid(), it->first, it->second.tile);
        }
        ++it;
    }
    w.coop_strokes_.ClearCommitted(kLocalStrokePreviewAuthor, info.stroke);
    if (!on_screen) {
        if (document) {
            document->SetModified(true);   // o documento mudou fora da tela
        }
        return;
    }
    w.update();
    emit w.historyChanged();
    emit w.strokeUpdated();
    emit w.strokeFinished();
}

void CanvasStrokeHandler::PublishWorkerStroke(CanvasWidget& w) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || job->publishing) return;
    job->publishing = true;
    while (std::optional<StrokeWorker::Result> result = job->worker.TakeResult()) {
        ApplyWorkerResult(w, *job, *result);
    }
    job->publishing = false;
    if (!job->worker.HasPending()) {
        job->worker.DiscardProgress();   // libera o lote pendente e o aviso para o próximo traço
        job->Watch(false);
        job->notice_timer.stop();
        job->shown.clear();
        job->document.reset();
        job->history.reset();
        if (CanvasBusyOverlay* overlay = w.BusyOverlay()) {
            overlay->HideBusyFor(BusySource::Stroke);
        }
    }
}

// Termina a pincelada pendente de `job`: encerra o traço aberto, espera o cálculo e publica.
void CanvasStrokeHandler::SettleWorkerJob(CanvasWidget& w, CanvasStrokeJob& job) {
    if (job.publishing || !job.worker.HasPending()) return;
    EndWorkerStroke(w, w.cursor_canvas_pos_);   // caneta ainda na mesa: a pincelada fecha aqui
    job.WaitShowingNotice();
    PublishWorkerStroke(w);
    RevealWorkerTiles(w, true);   // quem age no documento vê a tela em dia
}

void CanvasStrokeHandler::SettlePendingStroke(CanvasWidget& w) {
    CanvasStrokeLanding::FinishNow();
    CanvasStrokeQueue::Flush(w);
    CanvasAutoShapeRedraw::FinishNow();
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (job && job->ConcernsShownDocument()) {
        SettleWorkerJob(w, *job);
    }
}

void CanvasStrokeHandler::SettleAllStrokes(CanvasWidget& w) {
    CanvasStrokeLanding::FinishNow();
    CanvasStrokeQueue::Flush(w);
    CanvasAutoShapeRedraw::FinishNow();
    if (CanvasStrokeJob* job = CanvasStrokeJob::Find(w)) {
        SettleWorkerJob(w, *job);
    }
}

void CanvasStrokeHandler::ReleaseOpenStroke(CanvasWidget& w) {
    CanvasStrokeLanding::FinishNow();
    CanvasStrokeQueue::Flush(w);
    CanvasAutoShapeRedraw::FinishNow();
    EndWorkerStroke(w, w.cursor_canvas_pos_);
}

void CanvasStrokeHandler::SettleStrokesOn(Canvas& canvas) {
    CanvasStrokeLanding::FinishOn(canvas);
    CanvasAutoShapeRedraw::FinishOn(canvas);
    for (CanvasStrokeJob* job : CanvasStrokeJob::All()) {
        if (job->document.get() == &canvas) {
            SettleWorkerJob(job->Widget(), *job);
        }
    }
}

} // namespace Draw
