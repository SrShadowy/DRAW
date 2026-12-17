#pragma once

#include "../../brush/stroke_copy.hpp"
#include "../../brush/stroke_point.hpp"

#include <QElapsedTimer>
#include <QPointF>
#include <QTransform>
#include <cstdint>
#include <unordered_map>
#include <vector>

class QPainter;

namespace Draw {

class Canvas;

// Desenha previews ao vivo de tracos remotos sobre o canvas, sem mutar o documento oficial.
// Fica ativo ate o Commit correspondente chegar (evita piscar entre StrokeEnd e Commit).
class CoopStrokeOverlay {
public:
    static constexpr int kStaleStrokeMs = 15000;

    void Bind(const Canvas* canvas) noexcept { bound_ = canvas; }
    // `copies` (F41f): as cópias da simetria do traço; a prévia desenha o original e cada uma.
    void Begin(uint16_t author, uint32_t client_ref, double size_px,
               uint32_t color_rgba, bool is_eraser, const StrokeCopies& copies = {});
    void AddPoints(uint16_t author, uint32_t client_ref, const std::vector<StrokePoint>& points);
    void End(uint16_t author, uint32_t client_ref);
    void ClearCommitted(uint16_t author, uint32_t client_ref);
    void RemovePeer(uint16_t author);
    void Clear() noexcept;

    [[nodiscard]] bool HasActiveStroke(uint16_t author, uint32_t client_ref) const noexcept;
    [[nodiscard]] std::size_t ActiveCount() const noexcept { return strokes_.size(); }

    void Draw(QPainter& painter, const QTransform& canvas_to_screen, const Canvas* current) const;

private:
    struct Entry {
        uint16_t author = 0;
        uint32_t client_ref = 0;
        double size_px = 1.0;
        uint32_t color_rgba = 0;
        bool is_eraser = false;
        bool ended = false;
        QElapsedTimer last_update;
        std::vector<QPointF> points;
        StrokeCopies copies;
    };

    static uint64_t MakeKey(uint16_t author, uint32_t client_ref) noexcept;

    const Canvas* bound_ = nullptr;
    std::unordered_map<uint64_t, Entry> strokes_;
};

} // namespace Draw
