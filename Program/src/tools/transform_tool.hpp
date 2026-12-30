#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include "../core/linework/linework_history.hpp"
#include "transform_capture.hpp"
#include <QPainter>
#include <QImage>
#include <QRectF>
#include <QCursor>
#include <algorithm>
#include <QTransform>
#include <unordered_map>
#include <vector>

namespace Draw {

enum class TransformMode {
    ScaleRotate = 0,
    Skew,
    Distort
};

enum class TransformHandle {
    None = 0,
    Move,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
    Rotate
};

class TransformTool {
public:
    TransformTool() = default;
    ~TransformTool() = default;

    [[nodiscard]] bool IsActive() const noexcept {
        return is_active_;
    }
    // Alça agarrada no arraste em andamento (None fora dele).
    [[nodiscard]] TransformHandle DragHandle() const noexcept {
        return current_handle_;
    }
    [[nodiscard]] QRectF GetHandleRect(TransformHandle handle) const;   // em px do canvas
    [[nodiscard]] QRectF GetBoundingBox() const {
        double min_x = corners_[0].x();
        double max_x = corners_[0].x();
        double min_y = corners_[0].y();
        double max_y = corners_[0].y();
        for (int i = 1; i < 4; ++i) {
            min_x = std::min(min_x, corners_[i].x());
            max_x = std::max(max_x, corners_[i].x());
            min_y = std::min(min_y, corners_[i].y());
            max_y = std::max(max_y, corners_[i].y());
        }
        return QRectF(min_x, min_y, max_x - min_x, max_y - min_y);
    }
    void SetMode(TransformMode mode) noexcept {
        mode_ = mode;
    }
    [[nodiscard]] TransformMode Mode() const noexcept {
        return mode_;
    }
    // Zoom da vista (px de tela por px de canvas): o quadro, as alças e a folga do clique ficam
    // com o mesmo tamanho na tela em qualquer zoom. O canvas avisa antes de testar o clique.
    void SetViewZoom(double zoom) noexcept {
        view_zoom_ = zoom;
    }

    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& OldTiles() const noexcept {
        return orig_tiles_;
    }

    // A camada em que o gesto começou. O confirmar, o cancelar e o desfazer valem para ELA, mesmo
    // que a camada ativa tenha mudado no meio (0 = nenhuma, ou transformação de várias camadas).
    [[nodiscard]] int TargetLayerId() const noexcept {
        return target_layer_id_;
    }
    // Máscara e tinta molhada de antes do gesto, para o desfazer.
    [[nodiscard]] const TransformPlanes& OldPlanes() const noexcept {
        return planes_;
    }

    [[nodiscard]] bool IsPastedLayer() const noexcept {
        return is_pasted_layer_;
    }
    [[nodiscard]] int PastedLayerId() const noexcept {
        return pasted_layer_id_;
    }
    void ResetPastedState() noexcept {
        is_pasted_layer_ = false;
        pasted_layer_id_ = 0;
    }

    // F39c — transformar várias camadas com o mesmo gesto. Cada alvo guarda os ladrilhos de antes
    // (para cancelar e para o desfazer); as camadas continuam separadas.
    struct GroupTarget {
        int layer_id = 0;
        std::unordered_map<uint64_t, TilePtr> orig_tiles;
        TransformPlanes planes;
        // Camada Linework: os traços do gesto e, depois de confirmar, o que mudou neles.
        std::vector<LineworkStrokeId> strokes;
        LineworkChangeLog linework_changes;
    };
    [[nodiscard]] bool IsGroup() const noexcept {
        return !group_targets_.empty();
    }
    [[nodiscard]] const std::vector<GroupTarget>& GroupTargets() const noexcept {
        return group_targets_;
    }
    // Depois de confirmar e registrar no histórico: a próxima transformação volta a ser de uma camada.
    void ResetGroupState() noexcept {
        group_targets_.clear();
    }

    void Begin(Canvas& canvas);
    // F39c: começa a transformação das camadas `layer_ids` (ver CollectGestureTargets). O gizmo
    // cobre a seleção ou a união do conteúdo delas; sem conteúdo em nenhuma, não começa.
    void BeginGroup(Canvas& canvas, const std::vector<int>& layer_ids);
    void BeginPastedLayer(Canvas& canvas, int layer_id);
    RectI Confirm(Canvas& canvas);
    RectI Cancel(Canvas& canvas);

    void RotateDegrees(double deg);
    // Setas: desloca o quadro inteiro em px de canvas. Ignorado durante um arraste de alça.
    bool Nudge(double dx, double dy);
    void FlipH();
    void FlipV();

    bool MousePress(Vec2 canvas_pos);
    bool MouseMove(Vec2 canvas_pos, bool keep_aspect, bool ctrl_held = false);
    void MouseRelease();

    void DrawOverlay(QPainter& painter, const Canvas& canvas);
    [[nodiscard]] Qt::CursorShape GetCursor(Vec2 canvas_pos) const;

private:
    // Para onde a imagem capturada vai: a matriz (quando o quadro foi girado/distorcido) e a caixa
    // de destino no canvas. Uma por confirmação, a mesma para todas as camadas do gesto.
    struct Placement {
        QTransform xf;
        bool has_quad = false;
        QRect bounds;
    };
    [[nodiscard]] Placement ComputePlacement() const;
    // Linework: leva os nós pelo mesmo caminho da imagem; a espessura segue a escala no lugar do nó.
    [[nodiscard]] RectI TransformStrokes(Layer& layer, GroupTarget& target, const Placement& place) const;
    [[nodiscard]] static QImage Reshape(const QImage& image, const Placement& place);
    // Ajusta a seleção, desliga a ferramenta e devolve a área a recompor.
    RectI FinishConfirm(Canvas& canvas, const Placement& place);
    // A máscara da camada refaz o caminho dos pixels: volta ao estado do começo, é capturada e
    // gravada transformada.
    void PlaceTargetMask(Layer& layer, GroupTarget& target, const Placement& place, const Selection* selection) const;
    RectI ConfirmGroup(Canvas& canvas);
    RectI CancelGroup(Canvas& canvas);
    void ResetFrameToSource();

    TransformHandle HitTest(Vec2 canvas_pos) const;

    double view_zoom_ = 1;   // px de tela por px de canvas (alças e clique com tamanho fixo na tela)
    bool is_active_ = false;
    bool is_pasted_layer_ = false;
    int pasted_layer_id_ = 0;
    TransformMode mode_ = TransformMode::ScaleRotate;
    TransformHandle current_handle_ = TransformHandle::None;

    RectI src_rect_;
    RectI paint_limits_;   // até onde o Linework do gesto é pintado (LineworkPaintLimits)
    QRectF dst_rect_;
    QPointF corners_[4];
    bool is_distorted_ = false;

    QImage captured_image_;
    QImage captured_mask_;   // máscara do trecho, capturada junto (nula se a camada não tem)
    QImage masked_preview_;  // o que a prévia mostra quando a máscara esconde algo (nula = captured_image_)
    int target_layer_id_ = 0;
    TransformPlanes planes_;
    std::unordered_map<uint64_t, TilePtr> orig_tiles_;
    std::vector<GroupTarget> group_targets_;   // F39c: vazio = transformação de uma camada só
    Vec2 drag_start_pos_{0, 0};
    QRectF drag_start_rect_;
    QPointF drag_start_corners_[4];
};

} // namespace Draw
