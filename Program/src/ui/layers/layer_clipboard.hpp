#pragma once

#include <memory>
#include "../../core/base/types.hpp"

namespace Draw {

class Canvas;
class HistoryManager;
class Layer;

class LayerClipboard {
public:
    // Copia a camada ativa (ou a área selecionada dela) para o clipboard interno e do sistema
    static bool Copy(Canvas& canvas);

    // Copia e remove a camada ativa inteira (travada: nada muda; a única do documento: só copia). Recortar
    // uma área é Copy + apagar a seleção (CanvasSelectionHandler::Cut).
    static bool CutLayer(Canvas& canvas, HistoryManager* history = nullptr);

    // Cola a camada do clipboard interno (mesma folha ou outra) ou imagem externa do sistema
    static bool Paste(Canvas& canvas, HistoryManager* history = nullptr);

    // Verifica se há conteúdo colável no clipboard
    static bool CanPaste();

    // Limpa o buffer interno
    static void Clear();

private:
    static std::shared_ptr<Layer> copied_layer_;
    static RectI copied_rect_;
    static bool copied_from_selection_;
    static uint64_t clipboard_seq_;
};

} // namespace Draw
