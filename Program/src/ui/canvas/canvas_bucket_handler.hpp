#pragma once

#include "../../core/base/types.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../io/user_settings_bucket_io.hpp"
#include "../../tools/bucket_fill_mask.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

class QPainter;

namespace Draw {

class CanvasWidget;

// F23e — gesto do balde em andamento (arrastar ou laço). Os pixels mudam durante o gesto; o histórico
// recebe UM item ao soltar, com os tiles originais juntados aqui.
struct BucketGestureState {
    bool active = false;
    BucketGesture mode = BucketGesture::Click;
    int layer_id = 0;
    Vec2 last_pos{0, 0};
    std::vector<Vec2> lasso;
    FillMask filled;   // arrastar: áreas já pintadas neste gesto (não repinta)
    std::unordered_map<uint64_t, TilePtr> old_tiles;
};

// Clique continua em CanvasToolDispatcher::ApplyBucketToolFill (o caminho de sempre). Aqui ficam os
// gestos: Press/Move/Release devolvem true quando consumiram o evento.
class CanvasBucketHandler {
public:
    [[nodiscard]] static bool UsesGesture(const CanvasWidget& w) noexcept;
    static bool Press(CanvasWidget& w, Vec2 c_pos);
    static bool Move(CanvasWidget& w, Vec2 c_pos);
    static bool Release(CanvasWidget& w, Vec2 c_pos);
    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);

private:
    static void FillAt(CanvasWidget& w, Vec2 c_pos);
    static void Finish(CanvasWidget& w);
};

} // namespace Draw
