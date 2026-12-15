#pragma once

#include "../../core/base/types.hpp"

#include <QElapsedTimer>
#include <QString>
#include <QTransform>
#include <map>

class QPainter;

namespace Draw {

class Canvas;

// Cursores dos outros participantes do Draw Coop (F14/C1). Desenhados em coordenadas de TELA,
// com tamanho fixo em qualquer zoom; nunca tocam o Canvas. So aparecem sobre o documento da sala.
class CoopCursorOverlay {
public:
    void Bind(const Canvas* session_canvas) noexcept { bound_ = session_canvas; }
    [[nodiscard]] const Canvas* BoundCanvas() const noexcept { return bound_; }

    void Upsert(uint16_t peer_id, Vec2 canvas_pos, uint32_t color_rgba, const QString& nick, bool visible);
    void Remove(uint16_t peer_id);
    void Clear() noexcept;

    // `canvas_to_screen`: mesma transformacao usada pelos overlays em coordenadas de canvas.
    void Draw(QPainter& painter, const QTransform& canvas_to_screen, const Canvas* current) const;

    // Cursor parado ha mais que isto some (amigo foi tomar cafe / saiu do canvas).
    static constexpr qint64 kStaleCursorMs = 10000;

private:
    struct Entry {
        Vec2 pos;
        uint32_t color_rgba = 0;
        QString nick;
        bool visible = true;
        QElapsedTimer last_update;
    };
    std::map<uint16_t, Entry> cursors_;
    const Canvas* bound_ = nullptr;
};

} // namespace Draw
