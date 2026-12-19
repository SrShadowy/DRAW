#include "canvas_stroke_worker.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/tool_category.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QSinglePointEvent>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr const char* kJobObjectName = "draw_stroke_job";
constexpr const char* kWorkerEnv = "DRAW_STROKE_WORKER";
// A silhueta é um cinza translúcido, para não prometer a cor que a mistura vai dar.
constexpr uint32_t kPreviewRgba = 0x80808060u;
// Folga em volta do trecho novo da silhueta ao repintar (borda suavizada do traço da prévia).
constexpr int32_t kPreviewRepaintSlackPx = 2;
// A silhueta só ganha um ponto quando a caneta andou esta fração do tamanho do pincel: desenhar um
// caminho de milhares de pixels de largura com centenas de pontos custava 30–105 ms por repintura.
constexpr double kPreviewPointSpacingRatio = 0.1;
// Tempo de motor a partir do qual a silhueta vale a pena. Abaixo disto a tinta exata chega antes
// de o gesto atrapalhar; é o que mantém o traço curto sem o risco cinza.
constexpr int kPreviewEngineDelayMs = 120;
// Mesmo teto de pontos do overlay: além disto a prévia já não cabe e os pontos antigos não voltam.
constexpr std::size_t kPreviewMaxPoints = 8192;
// Espera a partir da qual o aviso aparece (pincelada rápida não pisca aviso).
constexpr int kNoticeDelayMs = 150;
// Revelação da tinta na tela: de quanto em quanto tempo sai um lote de ladrilhos.
constexpr int kRevealIntervalMs = 33;

// Pincel que a prova cobre: o de pigmento (a família do Óleo Real), sem airbrush.
bool IsPigmentBrush(const BrushParams& params) noexcept {
    return params.mode == BrushPaintMode::Smudge && params.mix_mode == ColorMixMode::Pigment &&
           !params.airbrush;
}

// Tecla que só segura uma função (modificadoras e o Espaço da mão), incluída a consulta de atalho.
bool IsHoldKey(const QEvent& event) {
    if (event.type() != QEvent::KeyPress && event.type() != QEvent::KeyRelease &&
        event.type() != QEvent::ShortcutOverride) {
        return false;
    }
    const int key = static_cast<const QKeyEvent&>(event).key();
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta ||
           key == Qt::Key_AltGr || key == Qt::Key_Space;
}

// O widget está dentro de um painel de camadas (as operações de camada mexem no documento)?
bool InsideLayerPanel(const QWidget* widget) {
    for (const QWidget* at = widget; at; at = at->parentWidget()) {
        if (at->inherits("Draw::LayerPanelWidget")) {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<CanvasStrokeJob*>& CanvasStrokeJob::All() {
    static std::vector<CanvasStrokeJob*> jobs;
    return jobs;
}

CanvasStrokeJob::~CanvasStrokeJob() {
    std::erase(All(), this);
    // A thread do trabalhador para aqui, antes de os membros deste objeto sumirem: um aviso a
    // caminho não pode encontrar um dono pela metade.
    worker.Stop();
}

bool CanvasStrokeJob::ConcernsShownDocument() const {
    return document && widget_.GetCanvas() == document;
}

CanvasStrokeJob::CanvasStrokeJob(CanvasWidget& widget) : QObject(&widget), widget_(widget) {
    setObjectName(QLatin1String(kJobObjectName));
    All().push_back(this);
    // Toda transação avisa antes de alterar um documento: a pincelada pendente nele termina antes.
    DocumentTransaction::SetBeforeMutationHook(&CanvasStrokeHandler::SettleStrokesOn);
    notice_timer.setSingleShot(true);
    notice_timer.setInterval(kNoticeDelayMs);
    notice_timer.callOnTimeout(this, [this]() {
        CanvasBusyOverlay* overlay = widget_.BusyOverlay();
        if (worker.HasPending() && !worker.StrokeOpen() && overlay && !overlay->IsBusy()) {
            overlay->ShowBusy(QStringLiteral("Aplicando pincelada…"), BusySource::Stroke);
        }
    });
    reveal_timer.setInterval(kRevealIntervalMs);
    reveal_timer.callOnTimeout(this, [this]() { CanvasStrokeHandler::RevealWorkerTiles(widget_, false); });
    // Os avisos vêm da thread do trabalhador; mostrar e publicar acontecem na da janela.
    worker.SetCallbacks(
        [this]() {
            QMetaObject::invokeMethod(
                this, [this]() { CanvasStrokeHandler::ShowWorkerProgress(widget_); }, Qt::QueuedConnection);
        },
        [this]() {
            QMetaObject::invokeMethod(
                this, [this]() { CanvasStrokeHandler::PublishWorkerStroke(widget_); }, Qt::QueuedConnection);
        });
}

CanvasStrokeJob* CanvasStrokeJob::Find(const CanvasWidget& widget) {
    return static_cast<CanvasStrokeJob*>(
        widget.findChild<QObject*>(QLatin1String(kJobObjectName), Qt::FindDirectChildrenOnly));
}

CanvasStrokeJob& CanvasStrokeJob::Of(CanvasWidget& widget) {
    CanvasStrokeJob* job = Find(widget);
    return job ? *job : *new CanvasStrokeJob(widget);
}

void CanvasStrokeJob::Watch(bool on) {
    if (on == watching_) {
        return;
    }
    watching_ = on;
    if (on) {
        QCoreApplication::instance()->installEventFilter(this);
    } else {
        QCoreApplication::instance()->removeEventFilter(this);
    }
}

void CanvasStrokeJob::QueueReveal(uint64_t key) {
    reveal_for = widget_.GetCanvas().get();
    if (reveal_waiting.insert(key).second) {
        reveal.push_back(key);
    }
    if (!reveal_timer.isActive()) {
        reveal_timer.start();
    }
}

// Quanto `event` tem de esperar a pincelada pendente. Quem ALTERA o documento não precisa estar
// aqui: toda transação avisa antes (SettleStrokesOn). Aqui ficam os comandos que podem ler ou
// fechar o documento sem transação.
CanvasStrokeJob::Wait CanvasStrokeJob::WaitFor(const QObject* target, const QEvent& event) const {
    switch (event.type()) {
        case QEvent::KeyPress:
        case QEvent::ShortcutOverride:
        case QEvent::Shortcut:
            return IsHoldKey(event) ? Wait::No : Wait::Always;   // um atalho pode salvar, fechar, exportar
        case QEvent::Close:
        case QEvent::Quit:
            return Wait::Always;
        case QEvent::TabletPress:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            if (!target->isWidgetType()) {
                return Wait::No;   // nível da janela: decide quando chegar ao widget que recebe
            }
            const auto* receiver = static_cast<const QWidget*>(target);
            const auto& press = static_cast<const QSinglePointEvent&>(event);
            if (receiver == &widget_) {
                // Na folha quem decide é o canvas (ChainsWorkerStroke); o botão lateral da caneta
                // pode disparar um atalho.
                const bool side_button = event.type() == QEvent::TabletPress &&
                                         (press.buttons() & (Qt::RightButton | Qt::MiddleButton));
                return side_button ? Wait::Always : Wait::No;
            }
            if (receiver->inherits("QMenu") || receiver->inherits("QMenuBar")) {
                return Wait::Always;
            }
            return InsideLayerPanel(receiver) ? Wait::IfShownDocument : Wait::No;
        }
        default:
            return Wait::No;   // roda, vista, foco, arrasto de controle, temporizadores, repintura
    }
}

bool CanvasStrokeJob::eventFilter(QObject* target, QEvent* event) {
    if (!worker.HasPending() || publishing) {
        return false;
    }
    const Wait wait = WaitFor(target, *event);
    if (wait == Wait::Always) {
        CanvasStrokeHandler::SettleAllStrokes(widget_);
    } else if (wait == Wait::IfShownDocument) {
        CanvasStrokeHandler::SettlePendingStroke(widget_);
    }
    return false;
}

bool CanvasStrokeHandler::StrokeOpen(const CanvasWidget& w) {
    if (w.brush_engine_.IsInStroke()) {
        return true;
    }
    const CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    return job && job->worker.StrokeOpen();
}

bool CanvasStrokeHandler::WorkerStrokePending(const CanvasWidget& w) {
    const CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    return job && job->worker.HasPending();
}

bool CanvasStrokeHandler::StrokeBusy(const CanvasWidget& w) {
    return StrokeOpen(w) || WorkerStrokePending(w) || CanvasStrokeQueue::PendingCount(w) > 0;
}

// O traço que começaria agora pode ir para o trabalhador (sem olhar ferramenta nem teclas)?
bool CanvasStrokeHandler::WorkerStrokeAllowed(const CanvasWidget& w) {
    const bool enabled = w.GetInputSettings().stroke_worker || qgetenv(kWorkerEnv) == "1";
    const BrushEngine& engine = w.brush_engine_;
    const Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    const bool plain_stroke = !w.CoopInSession() && !w.coop_hooks_.stroke_begin &&
                              !(layer && layer->PaintsOnMask()) &&
                              w.guide_state_.symmetry.settings.mode == SymmetryMode::Off &&
                              !w.guide_state_.guide.Snaps() && w.record_file_path_.empty();
    return enabled && plain_stroke && IsPigmentBrush(engine.Params()) && layer &&
           layer->Type() == LayerType::Raster && !layer->IsLinework();
}

bool CanvasStrokeHandler::ChainsWorkerStroke(const CanvasWidget& w, Qt::KeyboardModifiers mods) {
    const CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || !job->worker.HasPending() || job->worker.StrokeOpen() || !job->ConcernsShownDocument() ||
        !WorkerStrokeAllowed(w)) {
        return false;
    }
    // Só quando o aperto vai mesmo virar um traço de pincel, na camada dos traços pendentes.
    return w.canvas_->ActiveLayer()->Id() == job->worker.LayerId() &&
           IsPresetToolCategory(GetToolCategory(w.active_tool_id_)) && !w.transform_tool_.IsActive() &&
           !w.move_tool_.IsActive() && !w.ModifierHeld(ModifierFunction::StraightLine, mods);
}

bool CanvasStrokeHandler::TryBeginWorkerStroke(CanvasWidget& w, const StrokePoint& first, QPoint cursor_pt) {
    if (!WorkerStrokeAllowed(w)) {
        return false;
    }
    const BrushEngine& engine = w.brush_engine_;
    const int layer_id = w.canvas_->ActiveLayer()->Id();
    CanvasStrokeJob& job = CanvasStrokeJob::Of(w);
    if (job.worker.HasPending() && (!job.ConcernsShownDocument() || job.worker.LayerId() != layer_id)) {
        return false;   // pendência em outro documento ou camada: este traço vai pelo caminho de sempre
    }
    const bool queued_behind_stroke = job.worker.HasPending();
    if (!queued_behind_stroke) {
        job.document = w.canvas_;
        job.history = w.HistoryShared();
    }

    StrokeWorker::Setup setup;
    setup.layer_id = layer_id;
    setup.params = engine.Params();
    setup.color = engine.ActiveColor();
    setup.stabilizer_level = engine.StabilizerLevel();
    const double size_px = setup.params.size;
    const uint32_t stroke = job.worker.Begin(*w.canvas_, std::move(setup), first);
    job.strokes.push_back(CanvasStrokeJob::StrokeInfo{stroke, w.active_tool_id_, size_px});
    job.Watch(true);
    job.notice_timer.stop();
    if (CanvasBusyOverlay* overlay = w.BusyOverlay()) {
        overlay->HideBusyFor(BusySource::Stroke);   // a caneta voltou à mesa
    }

    job.last_point = first.pos;
    job.last_seen = first;
    job.last_cursor = cursor_pt;
    AddWorkerPreview(w, job, first, cursor_pt, true);
    if (queued_behind_stroke) {
        // Já se sabe que este traço vai esperar: a silhueta dele é útil desde o começo, mesmo que
        // o gesto seja curto.
        ActivateWorkerPreview(w, job);
    }
    return true;
}

// Leva a silhueta até o ponto (se a caneta andou o bastante, ou `force`) e repinta o trecho novo
// dela e o anel do cursor. Antes de a silhueta entrar, o ponto só é amostrado para o caso de ela
// ser necessária depois.
void CanvasStrokeHandler::AddWorkerPreview(CanvasWidget& w, CanvasStrokeJob& job, const StrokePoint& point,
                                           QPoint cursor_pt, bool force) {
    UpdateCursorAt(w, cursor_pt);
    if (job.strokes.empty()) {
        return;
    }
    CanvasStrokeJob::StrokeInfo& info = job.strokes.back();
    const Vec2 from = job.last_point;
    if (!force && (point.pos - from).Length() < info.size_px * kPreviewPointSpacingRatio) {
        return;
    }
    job.last_point = point.pos;
    if (!info.preview_active) {
        if (info.preview_points.size() < kPreviewMaxPoints) {
            info.preview_points.push_back(point);
        }
        return;
    }
    w.coop_strokes_.AddPoints(kLocalStrokePreviewAuthor, info.stroke, {point});
    const int32_t half = static_cast<int32_t>(std::ceil(info.size_px * 0.5)) + kPreviewRepaintSlackPx;
    const RectI segment(static_cast<int32_t>(std::floor(std::min(from.x, point.pos.x))) - half,
                        static_cast<int32_t>(std::floor(std::min(from.y, point.pos.y))) - half,
                        static_cast<int32_t>(std::ceil(std::max(from.x, point.pos.x))) + half + 1,
                        static_cast<int32_t>(std::ceil(std::max(from.y, point.pos.y))) + half + 1);
    w.update(MapCanvasRectToScreen(w, segment));
}

void CanvasStrokeHandler::ActivateWorkerPreview(CanvasWidget& w, CanvasStrokeJob& job) {
    if (job.strokes.empty()) {
        return;
    }
    CanvasStrokeJob::StrokeInfo& info = job.strokes.back();
    if (info.preview_active) {
        return;
    }
    info.preview_active = true;
    w.coop_strokes_.Bind(w.canvas_.get());
    w.coop_strokes_.Begin(kLocalStrokePreviewAuthor, info.stroke, info.size_px, kPreviewRgba, false);
    if (!info.preview_points.empty()) {
        w.coop_strokes_.AddPoints(kLocalStrokePreviewAuthor, info.stroke, info.preview_points);
        info.preview_points.clear();
    }
    w.update();   // o gesto inteiro entra de uma vez: uma repintura só, no limite
}

void CanvasStrokeHandler::MaybeActivateWorkerPreview(CanvasWidget& w, CanvasStrokeJob& job) {
    if (job.strokes.empty() || !job.ConcernsShownDocument() || !job.worker.StrokeOpen()) {
        return;
    }
    CanvasStrokeJob::StrokeInfo& info = job.strokes.back();
    if (info.preview_active) {
        return;
    }
    if (job.worker.PaintElapsedMs(info.stroke) < kPreviewEngineDelayMs) {
        return;
    }
    ActivateWorkerPreview(w, job);
}

bool CanvasStrokeHandler::AddWorkerPoint(CanvasWidget& w, const StrokePoint& point, QPoint cursor_pt) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || !job->worker.StrokeOpen()) return false;
    job->worker.AddPoint(point);
    job->last_seen = point;
    job->last_cursor = cursor_pt;
    AddWorkerPreview(w, *job, point, cursor_pt, false);
    MaybeActivateWorkerPreview(w, *job);
    return true;
}

bool CanvasStrokeHandler::TickWorkerStroke(CanvasWidget& w) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || !job->worker.StrokeOpen()) return false;
    job->worker.Tick();
    return true;
}

bool CanvasStrokeHandler::EndWorkerStroke(CanvasWidget& w, Vec2 c_pos) {
    CanvasStrokeJob* job = CanvasStrokeJob::Find(w);
    if (!job || !job->worker.StrokeOpen()) return false;
    w.is_mouse_drawing_ = false;
    w.catch_up_timer_.stop();
    job->worker.End();
    if (!job->strokes.empty()) {
        CanvasStrokeJob::StrokeInfo& info = job->strokes.back();
        if (info.preview_active) {
            AddWorkerPreview(w, *job, job->last_seen, job->last_cursor, true);   // a silhueta vai até o fim
            w.coop_strokes_.End(kLocalStrokePreviewAuthor, info.stroke);
        } else {
            info.preview_points.clear();   // o traço não chegou a merecer silhueta
        }
    }
    w.auto_shape_points_.clear();   // a prova não cobre a forma automática
    w.has_last_stroke_point_ = true;
    w.last_stroke_point_ = c_pos;
    job->notice_timer.start();
    return true;
}

} // namespace Draw
