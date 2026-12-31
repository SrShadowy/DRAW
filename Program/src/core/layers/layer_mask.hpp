#pragma once

#include "../canvas/canvas.hpp"
#include "../history/history_manager.hpp"

namespace Draw {

// F25 — máscara de camada: esconder e devolver partes da camada sem apagar pixels.
// A grade da máscara guarda QUANTO ESCONDE (ver Layer::MaskGrid). Cada operação aqui é UM item de
// desfazer (I2). Devolvem false quando não há o que fazer: camada inexistente, bloqueada ou que não
// é raster nem pasta, máscara que já existe (ou que não existe), seleção ausente.
class LayerMaskOps {
public:
    // Máscara nova com tudo à mostra.
    static bool Add(Canvas& canvas, HistoryManager& history, int layer_id);
    // Máscara nova que esconde tudo o que está FORA da seleção atual.
    static bool AddFromSelection(Canvas& canvas, HistoryManager& history, int layer_id);
    // Máscara nova com tudo escondido (para revelar pintando de branco).
    static bool AddHidingAll(Canvas& canvas, HistoryManager& history, int layer_id);
    // Desativa (a camada aparece inteira, a máscara fica guardada) ou reativa.
    static bool Deactivate(Canvas& canvas, HistoryManager& history, int layer_id);
    static bool Activate(Canvas& canvas, HistoryManager& history, int layer_id);
    // Troca o que esconde pelo que mostra, na folha inteira.
    static bool Invert(Canvas& canvas, HistoryManager& history, int layer_id);
    // Esconde ou mostra por inteiro o que está DENTRO da seleção atual; o resto da máscara fica.
    static bool HideSelection(Canvas& canvas, HistoryManager& history, int layer_id);
    static bool RevealSelection(Canvas& canvas, HistoryManager& history, int layer_id);
    // O que a máscara mostra (esconde menos da metade), como seleção. Vazia = não sobra nada à mostra.
    [[nodiscard]] static Selection ShownSelection(const Canvas& canvas, const Layer& layer);
    // Joga a máscara fora: a camada volta a aparecer inteira.
    static bool Remove(Canvas& canvas, HistoryManager& history, int layer_id);
    // Grava a máscara nos pixels (o que ela esconde é apagado de verdade) e a remove. Pasta não tem pixels: false.
    static bool Apply(Canvas& canvas, HistoryManager& history, int layer_id);

    // A camada pode ter máscara criada, excluída ou editada (existe, é raster ou pasta e não está travada).
    [[nodiscard]] static bool Accepts(const Canvas& canvas, const Layer* layer) noexcept;
};

} // namespace Draw
