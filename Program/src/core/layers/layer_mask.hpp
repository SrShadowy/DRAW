#pragma once

#include "../canvas/canvas.hpp"
#include "../history/history_manager.hpp"

namespace Draw {

// F25 — máscara de camada: esconder e devolver partes da camada sem apagar pixels.
// A grade da máscara guarda QUANTO ESCONDE (ver Layer::MaskGrid). Cada operação aqui é UM item de
// desfazer (I2). Devolvem false quando não há o que fazer: camada inexistente, bloqueada ou que não
// é raster, máscara que já existe (ou que não existe), seleção ausente.
class LayerMaskOps {
public:
    // Máscara nova com tudo à mostra.
    static bool Add(Canvas& canvas, HistoryManager& history, int layer_id);
    // Máscara nova que esconde tudo o que está FORA da seleção atual.
    static bool AddFromSelection(Canvas& canvas, HistoryManager& history, int layer_id);
    // Joga a máscara fora: a camada volta a aparecer inteira.
    static bool Remove(Canvas& canvas, HistoryManager& history, int layer_id);
    // Grava a máscara nos pixels (o que ela esconde é apagado de verdade) e a remove.
    static bool Apply(Canvas& canvas, HistoryManager& history, int layer_id);

    // A camada pode ter máscara criada, excluída ou aplicada (existe, é raster e não está bloqueada).
    [[nodiscard]] static bool Accepts(const Layer* layer) noexcept;
};

} // namespace Draw
