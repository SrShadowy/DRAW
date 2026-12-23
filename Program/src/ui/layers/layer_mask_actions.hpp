#pragma once

#include "../canvas/canvas_mask_overlay.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"
#include <QIcon>
#include <functional>

class QMenu;

namespace Draw {

class LayerPanelWidget;

// O que as ações da máscara pedem ao canvas. Vazio = painel sem canvas (testes): os itens somem.
struct LayerMaskHooks {
    std::function<bool(MaskView view)> is_view_on;
    std::function<void(MaskView view, bool on)> set_view;
    std::function<void(const Selection& selection)> select;
};

// F25 — máscara de camada no painel: criar, ver, desativar, inverter, aplicar, excluir e escolher se o
// pincel pinta nos pixels ou na máscara. Em sala do Draw Coop o que muda a máscara vai para todos; em
// qual das duas se pinta e o jeito de ver são de cada um.
class LayerMaskActions {
public:
    // Operação sobre a máscara de uma camada (LayerMaskOps), num passo de desfazer.
    using Operation = bool (*)(Canvas& canvas, HistoryManager& history, int layer_id);
    // Executa `operation`; se deu certo, atualiza as linhas e recompõe o canvas.
    static bool Run(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, const Layer* layer,
                    Operation operation);

    static void Add(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void AddHidingAll(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void AddFromSelection(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void Remove(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void Apply(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer);
    static void SetActive(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer, bool active);
    // O pincel passa a pintar na máscara (true) ou nos pixels (false) desta camada.
    static void SetPaintTarget(LayerPanelWidget& panel, Layer* layer, bool on_mask);
    // Liga ou desliga um jeito de ver a máscara. Ligar já deixa o pincel nela: é quando ela aparece.
    static void SetView(LayerPanelWidget& panel, Layer* layer, MaskView view, bool on);

    // Clique na miniatura da máscara: pintar nela ou voltar à camada; com Shift desativa ou reativa;
    // com Alt mostra só a máscara.
    static void OnChipClicked(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer,
                              Qt::KeyboardModifiers mods);
    // Submenu "Máscara de Camada" do menu de contexto de uma camada.
    static void AddMenuActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                               Layer* layer);
    // Miniatura da máscara para a linha da camada: branco mostra, preto esconde. Moldura azul = o pincel
    // pinta nela; X vermelho = desativada.
    [[nodiscard]] static QIcon ChipIcon(const Canvas& canvas, const Layer& layer, int size_px);
};

} // namespace Draw
