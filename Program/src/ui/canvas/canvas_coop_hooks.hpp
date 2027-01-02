#pragma once

#include "../../brush/brush_params.hpp"
#include "../../brush/stroke_point.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/linework/linework_history.hpp"
#include "../../net/coop_move.hpp"

#include <QString>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Draw {

// O que o canvas avisa e pede à sala do Draw Coop. Vazio fora de sala; quem preenche é o CoopController.
struct CanvasCoopHooks {
    std::function<bool(int layer_id)> allow_stroke;   // false = o traco nem comeca
    std::function<void(int layer_id, const BrushParams& params, Color32 color,
                       const StrokePoint& first)> stroke_begin;
    std::function<void(const StrokePoint& point)> stroke_point;
    std::function<void(int layer_id, const std::unordered_map<uint64_t, TilePtr>& old_tiles)> stroke_end;
    // Como stroke_end, mas o traço entra no mesmo passo de desfazer do submit_delta anterior.
    std::function<void(int layer_id, const std::unordered_map<uint64_t, TilePtr>& old_tiles)> joined_stroke_end;
    // true = `what` ainda nao sincroniza nesta sala: a UI avisa e NAO executa.
    std::function<bool(const QString& what)> blocks_edit;
    // Linework (C3b): transacao vetorial prestes a commitar. layer_id + log de mudancas.
    std::function<void(int layer_id, const LineworkChangeLog& log)> linework_changed;
    // C4: deltas por versao (CAS) e desfazer cooperativo.
    std::function<bool()> in_session;
    std::function<void(int layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                       const std::unordered_map<uint64_t, TilePtr>& old_tiles, bool join_previous)> submit_delta;
    std::function<uint64_t()> edit_stamp;   // o número da sala agora, para o MoveBase
    std::function<Coop::MoveSent(const Coop::MoveBase& base, Coop::PlaneMove move)> submit_move;
    std::function<void()> request_undo;
    std::function<void()> request_redo;
    // Colar/soltar imagem na sala: pede a camada ao Host e envia os pixels.
    std::function<void(const std::shared_ptr<Layer>& content)> paste_layer;
    std::function<bool(int32_t w, int32_t h, CanvasAnchor anchor, double dpi)> resize_canvas;   // F44d: só no anfitrião
    std::function<void()> layers_changed;   // a UI mudou a estrutura fora do painel
};

} // namespace Draw
