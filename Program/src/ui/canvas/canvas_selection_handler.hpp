#pragma once

#include "../../core/base/types.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../net/coop_move.hpp"
#include <functional>
#include <string>
#include <vector>

namespace Draw {

class CanvasWidget;
class SelectionLauncherWidget;

class CanvasSelectionHandler {
public:
    static void ConnectLauncher(CanvasWidget& widget, SelectionLauncherWidget& launcher);
    static void UpdateLauncher(CanvasWidget& widget);
    static void ExecuteCrop(CanvasWidget& widget);
    static void CropCanvas(CanvasWidget& widget, const RectI& target);
    // F44: muda o tamanho do canvas atual (um passo de desfazer), preservando o conteúdo.
    // F51: gira ou espelha o documento inteiro num passo de desfazer chamado `description`.
    static void ReorientCanvas(CanvasWidget& widget, CanvasOrientation op, const std::string& description);
    static void ResizeCanvas(CanvasWidget& widget,
                             int32_t new_width,
                             int32_t new_height,
                             CanvasAnchor anchor,
                             double dpi);
    static void InvertSelection(CanvasWidget& widget);
    // Troca a seleção por outra pronta (ex.: a da máscara da camada), num passo chamado `description`.
    static void ReplaceSelection(CanvasWidget& widget, const Selection& selection, const std::string& description);
    // Cresce (delta > 0) ou encolhe (delta < 0) a borda em |delta| px, com canto reto ou redondo.
    static void MorphSelection(CanvasWidget& widget, int32_t delta_px, bool round_corner);
    static void ClearSelection(CanvasWidget& widget);
    static void ClearSelectedArea(CanvasWidget& widget, const std::string& description);
    static void FillSelection(CanvasWidget& widget);
    // F39a (canvas_selection_targets.cpp): de onde o canvas lê as camadas selecionadas no painel.
    static void SetLayerSelectionProvider(CanvasWidget& widget, std::function<std::vector<int>()> provider);
    // F39: camadas que mover e transformar alcançam (seleção do painel + conteúdo de grupo). Vazio
    // = só a camada ativa, pelo caminho de sempre.
    [[nodiscard]] static std::vector<int> GestureTargets(const CanvasWidget& widget);
    // F39d — numa sala do Draw Coop: o gesto em grupo só vale se todas as camadas podem ser editadas
    // por mim. false = já avisou; não fazer o gesto.
    [[nodiscard]] static bool CoopAllowsTargets(const CanvasWidget& widget, const std::vector<int>& targets);
    // Grade de antes de cada camada do gesto (a ativa, se `targets` vazio) e da máscara dela, pelo
    // plano (coop_plane.hpp), para mandar à sala depois.
    [[nodiscard]] static Coop::MoveBase CoopGridsBefore(
        const CanvasWidget& widget, const std::vector<int>& targets);
    static void StartTransform(CanvasWidget& widget);
    static void ConfirmTransform(CanvasWidget& widget);
    static void CancelTransform(CanvasWidget& widget);
    // O documento vai ser trocado: desfaz Ctrl+T, Mover e gesto de Linework abertos, que guardam
    // retratos do conteúdo antigo.
    static void AbandonGestures(CanvasWidget& widget);
    static void MoveActiveLayer(CanvasWidget& widget, int32_t dx, int32_t dy);
    static void Copy(CanvasWidget& widget);
    static void Cut(CanvasWidget& widget);
    static void CutLayerInRoom(CanvasWidget& widget);
    static void StartPastedTransform(CanvasWidget& widget, int layer_id);
    static void Paste(CanvasWidget& widget);
};

} // namespace Draw
