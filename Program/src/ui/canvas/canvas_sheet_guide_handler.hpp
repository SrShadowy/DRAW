#pragma once

#include "../../tools/sheet_guides.hpp"
#include <QPointF>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QPainter;

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;
struct CropCanvasData;

// F41h/F41i — linhas-guia e margens da folha no canvas. Só apresentação (I7): não tocam pixels, histórico
// nem arquivo. Cada documento aberto tem as suas.

// Folga para pegar uma guia e para o encaixe puxar, em px de tela.
inline constexpr double kSheetGuideGrabPx = 5;
inline constexpr double kSheetGuideSnapPx = 8;

struct CanvasSheetGuideState {
    bool visible = true;
    bool locked = false;
    bool snap = true;

    using Documents = std::map<std::weak_ptr<Canvas>, SheetGuides, std::owner_less<std::weak_ptr<Canvas>>>;
    Documents documents;

    // Guia sendo puxada da régua ou arrastada. A lista só muda ao soltar.
    struct Drag {
        SheetAxis axis = SheetAxis::Vertical;
        std::optional<size_t> index{};   // vazio = guia nova
        double at = 0;
        QPointF screen{};
        bool outside = true;   // fora do canvas: soltar ali apaga (ou não cria)
        bool centered = false;   // travou no meio da folha
    };
    std::optional<Drag> drag;

    // O que o gesto de mover ou de transformar arrasta, como estava ao apertar. Vazio = sem encaixe.
    struct Grab {
        SheetBox box;
        Vec2 press;
        bool move_x = true;   // só a borda ou o canto agarrado encaixa; `whole` = a caixa toda
        bool move_y = true;
        bool whole = true;
        Vec2 handle{};
    };
    std::optional<Grab> grab;
};

class CanvasSheetGuideHandler {
public:
    [[nodiscard]] static const SheetGuides& Guides(const CanvasWidget& w);
    [[nodiscard]] static const CanvasSheetGuideState& State(const CanvasWidget& w);
    static void SetVisible(CanvasWidget& w, bool on);
    static void SetLocked(CanvasWidget& w, bool on);
    static void SetSnap(CanvasWidget& w, bool on);
    static void SetOptions(CanvasWidget& w, bool visible, bool snap);   // as duas, com um aviso só
    static void SetMargins(CanvasWidget& w, const SheetMargins& margins);
    static void AddAtCenter(CanvasWidget& w, SheetAxis axis);
    static void ClearLines(CanvasWidget& w);   // as margens ficam

    struct Hit {
        SheetAxis axis;
        size_t index;
    };
    // Guia que se pega neste ponto: à mostra, destravada, com Mover ou Régua na mão.
    [[nodiscard]] static std::optional<Hit> HitTest(const CanvasWidget& w, Vec2 canvas_pos);
    static void Remove(CanvasWidget& w, Hit guide);
    // A guia sai da lista e vira a régua livre da ferramenta Régua, onde o traço corre.
    static void TurnIntoRuler(CanvasWidget& w, Hit guide);

    // Arrastar uma guia. `view_pos` em coordenadas do canvas_widget.
    static void BeginPull(CanvasWidget& w, SheetAxis axis);
    static void DragTo(CanvasWidget& w, QPointF view_pos);
    static void EndDrag(CanvasWidget& w);
    static bool CancelDrag(CanvasWidget& w);
    // Guia existente, com as ferramentas Mover e Régua. true = o evento foi da guia.
    static bool HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Cursor de arrastar guia sob o ponteiro (false = nenhuma ali).
    static bool ApplyHoverCursor(CanvasWidget& w);

    // Encaixe (canvas_sheet_snap.cpp). Sem guia à mostra ou com ele desligado, devolvem o ponto recebido.
    [[nodiscard]] static Vec2 Snap(const CanvasWidget& w, Vec2 canvas_pos);
    static void GrabLayers(CanvasWidget& w, const std::vector<int>& layer_ids, Vec2 press);
    static void GrabTransform(CanvasWidget& w, Vec2 press);
    [[nodiscard]] static Vec2 SnapGrab(const CanvasWidget& w, Vec2 canvas_pos);

    // A folha mudou de tamanho ou de lado: as guias seguem o desenho, também ao desfazer e refazer.
    static void FollowSheet(CanvasWidget& w, const CropCanvasData& change, bool undo);
    // O mesmo na sala, onde só o deslocamento chega; o documento pode não ser o que está à mostra.
    static void FollowShift(CanvasWidget& w, const std::shared_ptr<Canvas>& document, double dx, double dy);
    static void FollowHistoryStep(CanvasWidget& w, bool undo);

    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);   // em coordenadas de canvas
    static void DrawReadout(QPainter& painter, const CanvasWidget& w);   // em coordenadas de tela

private:
    [[nodiscard]] static SheetGuides* Edit(CanvasWidget& w);
    static void Changed(CanvasWidget& w);
    static void SetDragCursor(CanvasWidget& w, SheetAxis axis);
    [[nodiscard]] static std::optional<SnapLines> ActiveLines(const CanvasWidget& w);
};

} // namespace Draw
