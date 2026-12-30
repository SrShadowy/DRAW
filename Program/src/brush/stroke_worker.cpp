#include "stroke_worker.hpp"
#include "../core/canvas/canvas_snapshot.hpp"
#include <utility>
#include <vector>

namespace Draw {

namespace {

// Abaixo disto a cópia dos ladrilhos não compensa abrir a região paralela.
constexpr int kParallelCopyMinTiles = 8;

// Cópias dos ladrilhos de `keys` como estão em `grid` (ausente = ponteiro vazio). Em paralelo: o
// pincel gigante toca mais de cem ladrilhos de 256 KB.
StrokeWorker::TileMap CopyTiles(const SparseGrid& grid, const std::vector<uint64_t>& keys) {
    const auto& tiles = grid.Tiles();
    std::vector<const Tile*> sources(keys.size(), nullptr);
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto found = tiles.find(keys[i]);
        sources[i] = (found != tiles.end()) ? found->second.get() : nullptr;
    }
    std::vector<TilePtr> copies(keys.size());
    const int count = static_cast<int>(keys.size());
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) if(count >= kParallelCopyMinTiles)
#endif
    for (int i = 0; i < count; ++i) {
        const size_t at = static_cast<size_t>(i);
        if (sources[at]) {
            copies[at] = std::make_shared<Tile>(*sources[at]);
        }
    }
    StrokeWorker::TileMap out;
    out.reserve(keys.size());
    for (size_t i = 0; i < keys.size(); ++i) {
        out.emplace(keys[i], std::move(copies[i]));
    }
    return out;
}

std::vector<uint64_t> KeysOf(const StrokeWorker::TileMap& tiles) {
    std::vector<uint64_t> keys;
    keys.reserve(tiles.size());
    for (const auto& [key, _] : tiles) {
        keys.push_back(key);
    }
    return keys;
}

// Os ladrilhos de `keys` na geração privada, como PONTEIROS: o resultado divide o ladrilho com ela
// em vez de copiar os pixels. Quem escrever em qualquer das duas grades copia antes (cópia na
// escrita), como manda o ShareTiles; o mesmo vale para o retrato de antes (SparseGrid::SnapshotTile).
StrokeWorker::TileMap ShareTilesOf(const SparseGrid& grid, const std::vector<uint64_t>& keys) {
    const auto& tiles = grid.Tiles();
    StrokeWorker::TileMap out;
    out.reserve(keys.size());
    for (const uint64_t key : keys) {
        const auto found = tiles.find(key);
        out.emplace(key, (found != tiles.end()) ? found->second : TilePtr{});
    }
    return out;
}

} // namespace

StrokeWorker::StrokeWorker() : thread_([this]() { Run(); }) {
    engine_.SetStampObserver([this]() { NoteStamp(); });
}

StrokeWorker::~StrokeWorker() {
    Stop();
}

void StrokeWorker::Stop() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
        on_progress_ = {};
        on_finished_ = {};
    }
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void StrokeWorker::SetCallbacks(std::function<void()> on_progress, std::function<void()> on_finished) {
    const std::lock_guard<std::mutex> lock(mutex_);
    on_progress_ = std::move(on_progress);
    on_finished_ = std::move(on_finished);
}

uint32_t StrokeWorker::Begin(const Canvas& document, Setup setup, const StrokePoint& first) {
    if (pending_strokes_ == 0) {
        work_ = ShareCanvasSnapshot(document);   // o trabalhador está parado: a geração pode ser trocada
    }
    const uint32_t stroke = next_stroke_++;
    ++pending_strokes_;
    stroke_open_ = true;
    layer_id_ = setup.layer_id;
    Op op{OpKind::Begin, first, std::make_shared<const Setup>(std::move(setup)), stroke};
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        ++unfinished_;
        ops_.push_back(std::move(op));
    }
    wake_.notify_one();
    return stroke;
}

void StrokeWorker::AddPoint(const StrokePoint& point) {
    Push(Op{OpKind::Point, point, nullptr, 0});
}

void StrokeWorker::Tick() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!ops_.empty()) {
            return;
        }
        ops_.push_back(Op{OpKind::Tick, {}, nullptr, 0});
    }
    wake_.notify_one();
}

void StrokeWorker::End() {
    stroke_open_ = false;
    Push(Op{OpKind::End, {}, nullptr, 0});
}

void StrokeWorker::WaitAllFinished() {
    std::unique_lock<std::mutex> lock(mutex_);
    done_.wait(lock, [this]() { return unfinished_ == 0; });
}

bool StrokeWorker::WaitAllFinishedFor(int ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    return done_.wait_for(lock, std::chrono::milliseconds(ms), [this]() { return unfinished_ == 0; });
}

StrokeWorker::ProgressMap StrokeWorker::TakeProgress() {
    const std::lock_guard<std::mutex> lock(mutex_);
    progress_announced_ = false;
    return std::exchange(progress_, ProgressMap{});
}

double StrokeWorker::PaintElapsedMs(uint32_t stroke) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return paint_stroke_ == stroke ? paint_ms_ : 0.0;
}

void StrokeWorker::DiscardProgress() {
    const std::lock_guard<std::mutex> lock(mutex_);
    progress_.clear();
    progress_announced_ = false;
}

std::optional<StrokeWorker::Result> StrokeWorker::TakeResult() {
    std::optional<Result> result;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (results_.empty()) {
            return std::nullopt;
        }
        result = std::move(results_.front());
        results_.pop_front();
    }
    --pending_strokes_;
    if (pending_strokes_ == 0) {
        work_.reset();   // solta a geração privada aqui, na thread que edita o documento
    }
    return result;
}

void StrokeWorker::Push(Op op) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        ops_.push_back(std::move(op));
    }
    wake_.notify_one();
}

void StrokeWorker::Run() {
    for (;;) {
        Op op;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this]() { return quit_ || !ops_.empty(); });
            if (quit_) {
                return;
            }
            op = ops_.front();
        }
        // O item só sai da fila depois de pintado: enquanto isso, um tique que chegue é descartado.
        const auto paint_started = std::chrono::steady_clock::now();
        Apply(op);
        const double paint_step_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - paint_started).count();
        std::optional<Result> result;
        if (op.kind == OpKind::End) {
            result = CollectResult();
        }
        std::function<void()> notify;   // cópia: o aviso roda fora da trava
        bool caught_up = false;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (op.kind == OpKind::Begin) {
                paint_stroke_ = op.stroke;
                paint_ms_ = paint_step_ms;
            } else if (op.kind == OpKind::Point || op.kind == OpKind::Tick) {
                paint_ms_ += paint_step_ms;
            }
            ops_.pop_front();
            caught_up = ops_.empty();
            if (result) {
                results_.push_back(std::move(*result));
                --unfinished_;
                notify = on_finished_;
            }
        }
        if (result) {
            done_.notify_all();
            if (notify) {
                notify();
            }
        } else if (caught_up) {
            Deliver();   // alcançou a caneta: o que falta mostrar vai agora, sem esperar o intervalo
        }
    }
}

void StrokeWorker::Apply(const Op& op) {
    Canvas& canvas = *work_;
    switch (op.kind) {
        case OpKind::Begin:
            engine_.SetParams(op.setup->params);
            engine_.SetActiveColor(op.setup->color);
            engine_.SetStabilizerLevel(op.setup->stabilizer_level);
            engine_.SetTargetLayerId(op.setup->layer_id);
            painting_stroke_ = op.stroke;
            painting_layer_id_ = op.setup->layer_id;
            dirty_.clear();
            last_delivery_ = std::chrono::steady_clock::now();
            engine_.BeginStroke(canvas, op.point);
            tick_armed_ = true;
            break;
        case OpKind::Point:
            engine_.UpdateStroke(canvas, op.point);
            tick_armed_ = true;
            break;
        case OpKind::Tick:
            if (tick_armed_) {
                engine_.StepCatchUp(canvas);
                tick_armed_ = engine_.HasPendingCatchUp();
            }
            break;
        case OpKind::End:
            engine_.EndStroke(canvas);
            break;
    }
}

void StrokeWorker::NoteStamp() {
    for (const auto& [tx, ty] : engine_.LastDirtyTiles()) {
        dirty_.insert(SparseGrid::MakeKey(tx, ty));
    }
    const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - last_delivery_);
    if (waited.count() >= kStrokeProgressIntervalMs) {
        Deliver();
    }
}

void StrokeWorker::Deliver() {
    // Se a janela ainda não recolheu o lote anterior, copiar de novo só ocuparia memória: o que
    // mudou fica em dirty_ e sai junto no próximo lote, depois da recolha.
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (progress_announced_) {
            last_delivery_ = std::chrono::steady_clock::now();
            return;
        }
    }
    last_delivery_ = std::chrono::steady_clock::now();
    const Layer* layer = work_->FindLayerById(painting_layer_id_);
    if (dirty_.empty() || !layer) {
        return;
    }
    const std::vector<uint64_t> keys(dirty_.begin(), dirty_.end());
    dirty_.clear();
    TileMap copies = CopyTiles(layer->Grid(), keys);
    std::function<void()> notify;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [key, tile] : copies) {
            progress_[key] = ProgressTile{std::move(tile), painting_stroke_};
        }
        if (!progress_announced_) {
            progress_announced_ = true;
            notify = on_progress_;
        }
    }
    if (notify) {
        notify();
    }
}

// O traço que acabou de terminar: o antes (os retratos do motor) e o depois de cada ladrilho que
// ele tocou. O que ainda não tinha sido entregue como progresso fica coberto pelo resultado.
StrokeWorker::Result StrokeWorker::CollectResult() {
    Result result;
    result.stroke = painting_stroke_;
    result.layer_id = painting_layer_id_;
    result.wet_clock = work_->WetClock();
    result.old_tiles = engine_.StrokeOldTiles();
    result.old_wet_tiles = engine_.StrokeOldWetTiles();
    if (const Layer* layer = work_->FindLayerById(painting_layer_id_)) {
        result.new_tiles = ShareTilesOf(layer->Grid(), KeysOf(result.old_tiles));
        result.new_wet_tiles = ShareTilesOf(layer->WetGrid(), KeysOf(result.old_wet_tiles));
    }
    engine_.ClearStrokeOldTiles();
    engine_.ClearStrokeOldWetTiles();
    dirty_.clear();
    return result;
}

} // namespace Draw
