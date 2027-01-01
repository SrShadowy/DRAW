#pragma once

#include <QPainter>
#include <QImage>
#include <QPixmap>
#include "../../core/base/types.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/canvas/view_state.hpp"
#include "../../tools/crop_tool.hpp"
#include "../../tools/selection_tool.hpp"

#include <unordered_map>
#include <cstdint>

namespace Draw {

// Renderizador especializado de fundo, guias, cursores e sobreposições do Canvas
// Anel do cursor quando o pincel vai apagar (cor transparente): traço e vão, em larguras da linha.
inline constexpr double kEraseRingDashPx = 4;

class CanvasOverlayRenderer {
public:
    // Como a folha é mostrada: em cores, em preto e branco ou em poucos tons (canvas_display_filter.hpp).
    enum class Filter { None, Gray, Tones };
    [[nodiscard]] static Filter FilterOf(const ViewState& view_state) noexcept;

    // Papel da folha (cor ou xadrez de transparência) e, em DrawPaper, o contorno dela.
    // Definidos em canvas_content_painter.cpp, com a costura das emendas.
    static void FillPaper(QPainter& painter, const Canvas& canvas, Filter filter = Filter::None);
    static void DrawPaper(QPainter& painter, const Canvas& canvas, Filter filter = Filter::None);
    static void DrawFilteredTiles(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                  const Canvas& canvas, const ViewState& view_state,
                                  QSizeF viewport_size, const QRect& target);
    static constexpr QRgb kPaperOutlineColor = qRgb(30, 30, 30);
    static constexpr float kPaperOutlineWidth = 1;   // em pixels da folha, centrado na borda dela
    static void DrawPaperOutline(QPainter& painter, const Canvas& canvas);
    // Com a vista girada cada ladrilho é desenhado como um quadrilátero à parte, e o arredondamento
    // do Qt pode deixar um pixel da emenda sem dono (aparece a cor do papel) ou com dois. Redesenha,
    // por cima de cada emenda dentro de `screen_rect`, uma faixa estreita já composta com o papel.
    // Sem rotação não faz nada: lá as emendas fecham exatas.
    static void DrawTileSeams(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                              const Canvas& canvas, const ViewState& view_state,
                              QSizeF viewport_size, const QRect& screen_rect);
    static void GetVisibleTileBounds(const ViewState& view_state, QSizeF viewport_size,
                                     int32_t canvas_width, int32_t canvas_height,
                                     int32_t& tx_min, int32_t& tx_max,
                                     int32_t& ty_min, int32_t& ty_max);
    static void GetVisibleTileBounds(const ViewState& view_state, QSizeF viewport_size,
                                     int32_t canvas_width, int32_t canvas_height,
                                     const QRectF& target_screen_rect,
                                     int32_t& tx_min, int32_t& tx_max,
                                     int32_t& ty_min, int32_t& ty_max);
    static constexpr double kPixelGridZoomThreshold = 3.0;
    static constexpr double kExactZoomEpsilon = 1e-4;
    static constexpr double kRotationEpsilon = 1e-5;

    // Determina se a renderização requer interpolação suave (SmoothPixmapTransform).
    // - Rotação sempre requer filtro suave para evitar serrilhado em eixos inclinados.
    // - Em 100% puro (1:1), 1 pixel do canvas corresponde a 1 pixel de tela: o filtro
    //   não altera a saída e desativá-lo otimiza o tempo de blit.
    // - Redução (< 1.0) sempre requer filtro para evitar perda de traços finos.
    // - Em ampliação moderada (1.0 < zoom < 3.0), como 108%, 109%, 125%, 150% e 200%,
    //   o filtro bilinear é essencial para evitar o efeito de pulo/duplicação irregular
    //   de pixels (beating artifacts) que deforma curvas e traços finos.
    // - Em alto zoom (>= 3.0), exibe a grade de pixels nítida para inspeção detalhada.
    [[nodiscard]] static bool NeedsSmoothFilter(const ViewState& view_state) noexcept;

    static void DrawTiledCanvas(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                int32_t tx_min, int32_t tx_max, int32_t ty_min, int32_t ty_max,
                                bool smooth_filter);
    static void DrawTiledCanvas(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                const ViewState& view_state, QSizeF viewport_size,
                                int32_t canvas_width, int32_t canvas_height,
                                const QRect& dirty_rect = QRect());
    // Pinta o "conteúdo do documento" na viewport: fundo do espaço de trabalho,
    // papel e ladrilhos, com a transformação de visão aplicada. É o caminho
    // único usado tanto para recompor o cache de viewport quanto para o repaint
    // direto; dois caminhos divergiriam com o tempo.
    // `dirty_rect` é em coordenadas de tela (lógicas) e limita o que é pintado.
    static void PaintCanvasContent(QPainter& painter,
                                   const std::unordered_map<uint64_t, QImage>& tile_cache,
                                   const Canvas& canvas, const ViewState& view_state,
                                   QSizeF viewport_size, const QRect& dirty_rect);
    // Vista espelhada ou em ângulo reto (canvas_right_angle_view.cpp). Falso = não é o caso dela.
    static bool PaintRightAngleView(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                    const Canvas& canvas, const ViewState& view_state,
                                    QSizeF viewport_size, const QRect& target);
    [[nodiscard]] static QColor WorkspaceColor();

    static void DrawBackground(QPainter& painter, const Canvas& canvas, const QImage& composite_image);
    static void DrawCrop(QPainter& painter, const Canvas& canvas, const CropTool& crop_tool);
    static void DrawSelection(QPainter& painter, const Canvas& canvas, const SelectionTool& tool, ToolId active_tool,
                              bool filled = false);
    static void DrawGradientLine(QPainter& painter, Vec2 start, Vec2 end, bool radial);
    // F23e: laço em andamento (balde), com o mesmo desenho da pré-visualização da seleção.
    static void DrawLassoPreview(QPainter& painter, const std::vector<Vec2>& points);
    static void DrawStraightLineGuide(QPainter& painter, Vec2 p0, Vec2 p1);
    // `erases`: o pincel está com a cor transparente e o traço vai apagar; o anel sai tracejado.
    static void DrawBrushCursor(QPainter& painter, double zoom, Vec2 cursor_pos, double brush_size,
                                bool erases = false);
    static QImage CreateThumbnailImage(const std::unordered_map<uint64_t, QImage>& tile_cache,
                                       int32_t canvas_width, int32_t canvas_height,
                                       int max_w, int max_h);
};


} // namespace Draw
