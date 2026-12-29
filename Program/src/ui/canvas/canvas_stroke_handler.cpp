#include "canvas_stroke_handler.hpp"
#include "../gpu/gpu_dab_accelerator.hpp"
#include "../gpu/gpu_stroke_view.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_cursor_region.hpp"
#include "canvas_stroke_area_notice.hpp"
#include "canvas_stroke_present.hpp"
#include "canvas_widget.hpp"
#include "../tool_panels/tool_palette.hpp"
#include "../../core/base/tool_category.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <cmath>
#include <algorithm>
#include <chrono>

namespace Draw {

namespace {

// O nivel do estabilizador em uso e configurado a parte (SetStabilizerLevel), nao vem de
// Params().stabilizer: o Host precisa do nivel EFETIVO para reproduzir o mesmo traco.
BrushParams EffectiveParams(const BrushEngine& engine) {
    BrushParams params = engine.Params();
    params.stabilizer = static_cast<StabilizerLevel>(engine.StabilizerLevel());
    return params;
}

// Alcance do filtro suave da tela, em pixels do canvas, para cada lado de um pixel alterado.
constexpr int kSmoothFilterReachPx = 1;
// Folga em volta da linha-guia da reta ao repintar: a espessura dela (1,5 px do canvas, escalada
// pelo zoom) mais o antisserrilhado.
constexpr double kGuideStrokeCanvasPx = 1.5;
constexpr int kGuideRepaintSlackPx = 2;


} // namespace

void CanvasStrokeHandler::BeginStrokeTransaction(CanvasWidget& w) {
    if (w.canvas_) {
        // O nome da ferramenta, para o painel de histórico dizer "Caneta", "Borracha"...
        w.stroke_tx_ = std::make_unique<DocumentTransaction>(
            *w.canvas_, w.History(), ToolCategoryShortName(GetToolCategory(w.active_tool_id_)));
    }
}

void CanvasStrokeHandler::AdoptStrokeOldTiles(DocumentTransaction& tx, const BrushEngine& engine,
                                              int layer_id) {
    if (engine.PaintsMask()) {
        tx.AdoptOldMaskTiles(layer_id, engine.StrokeOldTiles());
        return;
    }
    tx.AdoptOldTiles(layer_id, engine.StrokeOldTiles());
    tx.AdoptOldWetTiles(layer_id, engine.StrokeOldWetTiles());
}

bool CanvasStrokeHandler::PrepareStrokeTarget(CanvasWidget& w) {
    const Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    const bool on_mask = layer && layer->PaintsOnMask();
    w.brush_engine_.SetPaintsMask(on_mask);
    // F64d (BETA): o motor negocia com o acelerador o que o traço usa. Simetria (outros motores
    // escrevem na mesma camada pelo processador) e sala (o resultado tem de ser o do anfitrião) são
    // contexto que só a tela conhece, então vão junto como requisitos.
    DabFeatures context = 0;
    if (w.guide_state_.symmetry.settings.mode != SymmetryMode::Off) {
        context = context | DabFeature::MirroredCopies;
    }
    if (w.coop_hooks_.stroke_begin) {
        context = context | DabFeature::RoomSession;
    }
    GpuDabAccelerator* accelerator = GpuDabAccelerator::Shared();
    if (accelerator && layer) {
        // Camada residente: só quando a pilha em volta da camada deixa mostrá-la direto da placa.
        const bool resident = GpuStrokeView::WhyNot(*w.canvas_, *layer, w.view_state_) == nullptr;
        accelerator->PrepareResident(resident ? layer : nullptr);
    }
    w.brush_engine_.SetDabAccelerator(accelerator, context);
    WarnIfStrokeAreaHasNoLines(w, w.brush_engine_.Params());
    return true;
}

GpuDabAccelerator* CanvasStrokeHandler::ResidentAccelerator(const CanvasWidget& w) {
    if (!w.brush_engine_.TilesDeferred()) {
        return nullptr;
    }
    GpuDabAccelerator* accelerator = GpuDabAccelerator::Shared();
    return (accelerator && accelerator->IsResident()) ? accelerator : nullptr;
}

void CanvasStrokeHandler::PaintResidentStroke(CanvasWidget& w, QPainter& painter, const QRect& screen_rect) {
    if (GpuDabAccelerator* accelerator = ResidentAccelerator(w)) {
        accelerator->PaintResidentOver(painter, *w.canvas_, w.view_state_, QSize(w.width(), w.height()), screen_rect);
    }
}

void CanvasStrokeHandler::CommitStrokeTransaction(CanvasWidget& w) {
    if (w.stroke_tx_ && w.canvas_) {
        Layer* cur = w.canvas_->ActiveLayer();
        if (cur) {
            AdoptStrokeOldTiles(*w.stroke_tx_, w.brush_engine_, cur->Id());
            w.stroke_tx_->Commit();
            emit w.historyChanged();
        }
        w.brush_engine_.ClearStrokeOldTiles();
        w.brush_engine_.ClearStrokeOldWetTiles();
        w.FlushPendingDirtyTiles();
        w.viewport_cache_.Invalidate();
        w.stroke_tx_.reset();
    }
}

QRect CanvasStrokeHandler::CalculateCursorScreenRect(const CanvasWidget& w, QPoint screen_pt) {
    double r = w.brush_engine_.Params().size * 0.5 * w.ViewportZoom();
    int ir = static_cast<int>(std::ceil(r)) + kCursorRingMarginPx;
    return QRect(screen_pt.x() - ir, screen_pt.y() - ir, ir * 2 + 1, ir * 2 + 1);
}

QRect CanvasStrokeHandler::MapCanvasRectToScreen(const CanvasWidget& w, const RectI& canvas_rect) {
    if (canvas_rect.IsEmpty() || !w.canvas_) {
        return QRect();
    }
    // O filtro suave da tela mistura cada pixel do canvas com o vizinho: um pixel alterado aparece
    // até um pixel de canvas além dele, o que em zoom alto são vários pixels de tela.
    const double left = canvas_rect.x0 - kSmoothFilterReachPx;
    const double top = canvas_rect.y0 - kSmoothFilterReachPx;
    const double right = canvas_rect.x1 + kSmoothFilterReachPx;
    const double bottom = canvas_rect.y1 + kSmoothFilterReachPx;
    Vec2 sc(w.width() * 0.5, w.height() * 0.5);
    Vec2 c0 = w.CanvasToScreen(Vec2(left, top), sc);
    Vec2 c1 = w.CanvasToScreen(Vec2(right, top), sc);
    Vec2 c2 = w.CanvasToScreen(Vec2(left, bottom), sc);
    Vec2 c3 = w.CanvasToScreen(Vec2(right, bottom), sc);
    double min_x = std::min({c0.x, c1.x, c2.x, c3.x});
    double max_x = std::max({c0.x, c1.x, c2.x, c3.x});
    double min_y = std::min({c0.y, c1.y, c2.y, c3.y});
    double max_y = std::max({c0.y, c1.y, c2.y, c3.y});
    int x1 = static_cast<int>(std::floor(min_x)) - 2;
    int y1 = static_cast<int>(std::floor(min_y)) - 2;
    int x2 = static_cast<int>(std::ceil(max_x)) + 2;
    int y2 = static_cast<int>(std::ceil(max_y)) + 2;
    return QRect(x1, y1, x2 - x1, y2 - y1);
}

void CanvasStrokeHandler::UpdateCursorAt(CanvasWidget& w, QPoint screen_pt) {
    QRect new_rect = CalculateCursorScreenRect(w, screen_pt);
    QRect dirty = w.last_cursor_screen_rect_.isValid() ? w.last_cursor_screen_rect_.united(new_rect) : new_rect;
    w.last_cursor_screen_rect_ = new_rect;
    // A linha-guia do Shift vai do último ponto até o cursor: fora do anel. Sem repintar a guia
    // anterior, pedaços dela ficavam na tela como rastro pontilhado.
    const QRect guide = StraightGuideScreenRect(w);
    QRegion region(dirty);
    region += w.last_guide_screen_rect_;
    region += guide;
    w.last_guide_screen_rect_ = guide;
    if (!region.isEmpty()) {
        w.update(region);
        return;
    }
    if (!dirty.isEmpty()) {
        w.update(dirty);
    }
}

QRect CanvasStrokeHandler::StraightGuideScreenRect(const CanvasWidget& w) {
    if (!w.ModifierHeld(ModifierFunction::StraightLine) || !StraightLineShiftAvailable(w)) {
        return QRect();
    }
    const Vec2 center(w.width() * 0.5, w.height() * 0.5);
    const Vec2 a = w.CanvasToScreen(w.last_stroke_point_, center);
    const Vec2 b = w.CanvasToScreen(w.cursor_canvas_pos_, center);
    const int margin = static_cast<int>(std::ceil(kGuideStrokeCanvasPx * w.ViewportZoom())) +
                       kGuideRepaintSlackPx;
    const QRect line = QRectF(QPointF(a.x, a.y), QPointF(b.x, b.y)).normalized().toAlignedRect();
    return line.adjusted(-margin, -margin, margin, margin);
}

bool CanvasStrokeHandler::StraightLineShiftAvailable(const CanvasWidget& w) {
    if (!w.has_last_stroke_point_ || w.ModifierHeld(ModifierFunction::Pan)) {
        return false;
    }
    if (w.transform_tool_.IsActive() || w.move_tool_.IsActive()) {
        return false;
    }
    return IsPresetToolCategory(GetToolCategory(w.active_tool_id_));
}

void CanvasStrokeHandler::DrawStraightLine(CanvasWidget& w, Vec2 p0, Vec2 p1) {
    const double dist = std::hypot(p1.x - p0.x, p1.y - p0.y);
    const int steps = std::max(2, static_cast<int>(dist / 2.0));
    std::vector<Vec2> path;
    path.reserve(static_cast<size_t>(steps) + 1);
    path.push_back(p0);
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        path.push_back(Vec2(p0.x + (p1.x - p0.x) * t, p0.y + (p1.y - p0.y) * t));
    }
    DrawPath(w, path, DRAW_UI_TEXT("Draw::UiText", "Linha Reta"));
}

void CanvasStrokeHandler::DrawPath(CanvasWidget& w, std::span<const Vec2> path, const char* name,
                                   const PathUnderlay& underlay) {
    if (!w.canvas_) {
        return;
    }
    Layer* cur = w.canvas_->ActiveLayer();
    const int layer_id = cur ? cur->Id() : -1;
    if (w.coop_hooks_.allow_stroke && !w.coop_hooks_.allow_stroke(layer_id)) {
        return;
    }
    SettlePendingStroke(w);   // pintado direto no documento: nada pode estar pendente
    if (w.stroke_tx_) {
        return;   // com um traço aberto, este não começa por cima dele
    }
    // A transação fica em stroke_tx_ enquanto o caminho é pintado: é onde as cópias da simetria
    // (F41e) entregam os retratos delas, para o traço e as cópias serem um passo de desfazer só.
    w.stroke_tx_ = std::make_unique<DocumentTransaction>(*w.canvas_, w.History(), name);
    const std::unordered_map<uint64_t, TilePtr> under_tiles =
        underlay ? underlay() : std::unordered_map<uint64_t, TilePtr>{};
    if (cur && !under_tiles.empty()) {
        w.stroke_tx_->CaptureWrittenTiles(*cur, under_tiles);
    }
    // Só depois do que vai por baixo: a camada residente na placa é copiada aqui (F64).
    if (!path.empty() && PrepareStrokeTarget(w)) {
        StampPath(w, path, layer_id, /*live_in_room=*/!underlay);
    }

    const bool changed = cur && (!path.empty() || !under_tiles.empty());
    if (changed) {
        if (!path.empty()) {
            AdoptStrokeOldTiles(*w.stroke_tx_, w.brush_engine_, cur->Id());
        }
        w.stroke_tx_->Commit();
        if (underlay) {
            w.CoopSubmitTransaction(*w.stroke_tx_);
        }
        emit w.historyChanged();
    }
    w.stroke_tx_.reset();   // sem camada ativa, desfaz o que tiver sido pintado
    std::vector<std::pair<int32_t, int32_t>> all_modified_tiles;
    if (!path.empty()) {
        const auto& old_tiles = w.brush_engine_.StrokeOldTiles();
        all_modified_tiles.reserve(old_tiles.size() + w.brush_engine_.LastDirtyTiles().size());
        for (const auto& [key, _] : old_tiles) {
            all_modified_tiles.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        }
        for (const auto& pt : w.brush_engine_.LastDirtyTiles()) {
            all_modified_tiles.push_back(pt);
        }
        std::sort(all_modified_tiles.begin(), all_modified_tiles.end());
        all_modified_tiles.erase(std::unique(all_modified_tiles.begin(), all_modified_tiles.end()), all_modified_tiles.end());
    }

    w.UpdateCompositeTiles(all_modified_tiles);
    w.FlushPendingDirtyTiles();   // os ladrilhos das cópias
    w.brush_engine_.ClearStrokeOldTiles();
    w.brush_engine_.ClearStrokeOldWetTiles();
    w.viewport_cache_.Invalidate();
    w.update();
    if (!changed) {
        return;
    }
    emit w.strokeUpdated();
    emit w.strokeFinished();
}

void CanvasStrokeHandler::StampPath(CanvasWidget& w, std::span<const Vec2> path, int layer_id, bool live_in_room) {
    const int prev_stab = w.brush_engine_.StabilizerLevel();
    w.brush_engine_.SetStabilizerLevel(0);
    const auto at = [&path](size_t i) { return StrokePoint(path[i], 1.0, 0.0, 0.0); };
    const StrokePoint first = at(0);
    const StrokePresentScope present(w, w.brush_engine_);   // o caminho inteiro é um passo só
    w.brush_engine_.BeginStroke(*w.canvas_, first);
    CanvasSymmetryHandler::BeginStroke(w, first);   // as cópias saem com o estabilizador daqui (0)
    if (live_in_room && w.coop_hooks_.stroke_begin) {
        w.coop_hooks_.stroke_begin(layer_id, EffectiveParams(w.brush_engine_), w.brush_engine_.ActiveColor(), first);
    }
    for (size_t i = 1; i < path.size(); ++i) {
        const StrokePoint pt = at(i);
        w.brush_engine_.UpdateStroke(*w.canvas_, pt);
        // Tudo é pintado aqui dentro: cada passo deixa marcado o que pintou, para a repintura do
        // meio (traço pesado) mostrar tudo e não só o último carimbo.
        w.pending_dirty_tiles_.MarkRects(w.brush_engine_.LastDirtyTiles(), w.brush_engine_.LastDirtyTileRects());
        CanvasSymmetryHandler::UpdateStroke(w, pt);
        if (live_in_room && w.coop_hooks_.stroke_point) {
            w.coop_hooks_.stroke_point(pt);
        }
    }
    w.brush_engine_.EndStroke(*w.canvas_);
    CanvasSymmetryHandler::EndStroke(w);
    w.brush_engine_.SetStabilizerLevel(prev_stab);
    if (live_in_room && w.coop_hooks_.stroke_end) {
        w.coop_hooks_.stroke_end(layer_id, w.LiveStrokeOldTiles());
    }
    CanvasSymmetryHandler::ReleaseRoomTiles(w);
}

void CanvasStrokeHandler::ProcessStrokeInput(CanvasWidget& w, Vec2 screen_pos, double pressure, double tilt, double azimuth, double timestamp) {
    if (!w.canvas_) {
        return;
    }
    Layer* active = w.canvas_->ActiveLayer();
    if (active && !active->TakesPaint()) {
        for (size_t i = 0; i < w.canvas_->LayerCount(); ++i) {
            if (w.canvas_->GetLayer(i)->Type() == LayerType::Raster) {
                w.canvas_->SetActiveLayerIndex(i);
                emit w.historyChanged();
                break;
            }
        }
    }

    // F41c/F41d: o encaixe na guia vem antes do StrokePoint, então motor, gravação e coop recebem
    // o mesmo ponto (I8).
    const Vec2 canvas_pos = CanvasGuideHandler::SnapStrokePoint(
        w, w.MapScreenToCanvas(QPointF(screen_pos.x, screen_pos.y)));
    StrokePoint pt(canvas_pos, pressure, tilt, azimuth, timestamp);
    w.stroke_input_.last = {screen_pos, pressure, tilt, azimuth, timestamp};   // F19: airbrush parado
    w.stroke_input_.since_last.start();
    const QPoint cursor_pt(static_cast<int>(std::round(screen_pos.x)), static_cast<int>(std::round(screen_pos.y)));
    if (AddWorkerPoint(w, pt, cursor_pt)) {
        return;   // pincelada em segundo plano (prova de conceito): o ponto foi para o trabalhador
    }

    (void)w.perf_monitor_.TakeStrokePresentMs();   // repintura de outro passo não entra neste
    const auto t0 = std::chrono::high_resolution_clock::now();
    const StrokePresentScope present(w, w.brush_engine_);   // traço pesado: a tela acompanha
    if (!w.brush_engine_.IsInStroke()) {
        const int layer_id = w.canvas_->ActiveLayer() ? w.canvas_->ActiveLayer()->Id() : -1;
        if (w.coop_hooks_.allow_stroke && !w.coop_hooks_.allow_stroke(layer_id)) {
            return;   // Draw Coop: camada sem permissao nesta sala (o gancho ja avisou)
        }
        if (!PrepareStrokeTarget(w)) {
            return;   // F25: pintar na máscara ainda não sincroniza na sala
        }
        if (TryBeginWorkerStroke(w, pt, cursor_pt)) {
            return;
        }
        BeginStrokeTransaction(w);
        if (!w.record_file_path_.empty()) {
            RecordedStroke rec;
            rec.params = w.brush_engine_.Params();
            rec.color = w.brush_engine_.ActiveColor();
            rec.target_layer_id = w.canvas_->ActiveLayer() ? w.canvas_->ActiveLayer()->Id() : -1;
            rec.points.push_back(pt);
            w.recorded_session_.strokes.push_back(std::move(rec));
        }
        w.brush_engine_.BeginStroke(*w.canvas_, pt);
        CanvasSymmetryHandler::BeginStroke(w, pt);   // F41e: as cópias começam junto
        if (!CanvasSymmetryHandler::StrokeHasCopies(w) && !w.brush_engine_.PaintsMask()) {
            CanvasAutoShapeHandler::RecordPoint(w, pt, true);
        }
        if (w.coop_hooks_.stroke_begin) {
            w.coop_stroke_layer_id_ = layer_id;
            w.coop_last_raw_point_ = pt;
            w.coop_hooks_.stroke_begin(layer_id, EffectiveParams(w.brush_engine_),
                                       w.brush_engine_.ActiveColor(), pt);
        }
    } else {
        if (!w.record_file_path_.empty() && !w.recorded_session_.strokes.empty()) {
            w.recorded_session_.strokes.back().points.push_back(pt);
        }
        w.brush_engine_.UpdateStroke(*w.canvas_, pt);
        CanvasSymmetryHandler::UpdateStroke(w, pt);
        if (!CanvasSymmetryHandler::StrokeHasCopies(w) && !w.brush_engine_.PaintsMask()) {
            CanvasAutoShapeHandler::RecordPoint(w, pt, false);
        }
        if (w.coop_stroke_layer_id_ >= 0 && w.coop_hooks_.stroke_point) {
            w.coop_last_raw_point_ = pt;
            w.coop_hooks_.stroke_point(pt);
        }
    }
    const auto t1 = std::chrono::high_resolution_clock::now();
    // O tempo do carimbo no HUD é o do motor: a repintura feita no meio do passo sai da conta.
    const double step_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    w.perf_monitor_.RecordDabTime(step_ms - w.perf_monitor_.TakeStrokePresentMs());

    // Só o trecho carimbado de cada ladrilho é recomposto na tela.
    w.pending_dirty_tiles_.MarkRects(w.brush_engine_.LastDirtyTiles(), w.brush_engine_.LastDirtyTileRects());

    const QRect cursor_rect = CalculateCursorScreenRect(w, cursor_pt);
    const QRect dirty_screen = MapCanvasRectToScreen(w, w.brush_engine_.LastDirtyRect());
    // Em 100% ou menos repintar o retângulo inteiro é quase uma cópia e sai mais barato que o
    // recorte em faixas; ampliada, cada pixel repintado custa (medições em done.md). Com a vista
    // girada fica o retângulo: ali o Qt não pinta um recorte igual ao todo, e mais recortes
    // espalhariam essa diferença (até 3/255, medida) por mais pixels.
    const bool ring_bands = w.ViewportZoom() > 1 && w.view_state_.rotation_rad == 0;
    const QRegion combined = ring_bands
        ? StrokeRepaintRegion(dirty_screen, cursor_rect, w.last_cursor_screen_rect_)
        : QRegion(StrokeRepaintBounds(dirty_screen, cursor_rect, w.last_cursor_screen_rect_));
    w.last_cursor_screen_rect_ = cursor_rect;

    if (!combined.isEmpty()) {
        w.update(combined);
    } else {
        w.update();
    }
}

} // namespace Draw
