#include "canvas_overlay_renderer.hpp"
#include "../theme/live_theme.hpp"
#include "canvas_display_filter.hpp"
#include "canvas_selection_preview.hpp"
#include "../../render/tile_projection_cache.hpp"
#include "../../core/selection/selection_outline.hpp"
#include <QPainterPath>
#include <cmath>
#include <optional>

namespace Draw {

namespace {

// Vista só deslocada (zoom 100%, sem giro, sem escala de tela): o Qt arredonda a posição de CADA
// ladrilho sozinho, e meio pixel negativo vai para um lado enquanto o positivo vai para o outro
// (-109,5 -> -110; 146,5 -> 147). Sobrava uma coluna/linha de papel na emenda. Arredondando o
// deslocamento uma vez, todos os ladrilhos caem em pixel inteiro e encostam.
void SnapTranslationToWholePixels(QPainter& painter) {
    const QTransform world = painter.worldTransform();
    // As duas contas: tela a 200% com zoom de 50% dá escala 1 no total, mas o zoom existe e não pode
    // ser trocado por um deslocamento puro.
    if (world.type() != QTransform::TxTranslate ||
        painter.combinedTransform().type() != QTransform::TxTranslate) {
        return;
    }
    painter.setWorldTransform(QTransform::fromTranslate(std::round(world.dx()), std::round(world.dy())));
}

// Espessura, em px de tela, das linhas de apoio desenhadas sobre o canvas.
constexpr double kCropFramePenPx = 2;
constexpr double kGradientLinePenPx = 2;

// Caneta cosmética: espessura e tracejado em px de tela, iguais em qualquer zoom (em px de canvas
// a linha sumia num canvas grande visto de longe).
QPen ScreenPen(const QColor& color, double width_px, Qt::PenStyle style) {
    QPen pen(color, width_px, style);
    pen.setCosmetic(true);
    return pen;
}

} // namespace

void CanvasOverlayRenderer::DrawTiledCanvas(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                            int32_t tx_min, int32_t tx_max, int32_t ty_min, int32_t ty_max,
                                            bool smooth_filter) {
    bool prev_aa = painter.testRenderHint(QPainter::Antialiasing);
    bool prev_smooth = painter.testRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, smooth_filter);
    for (int32_t ty = ty_min; ty <= ty_max; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            uint64_t key = MakeTileKey(tx, ty);
            auto it = tile_cache.find(key);
            if (it != tile_cache.end()) {
                painter.drawImage(tx * Tile::SIZE, ty * Tile::SIZE, it->second);
            }
        }
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform, prev_smooth);
    painter.setRenderHint(QPainter::Antialiasing, prev_aa);
}

void CanvasOverlayRenderer::GetVisibleTileBounds(const ViewState& view_state, QSizeF viewport_size,
                                                 int32_t canvas_width, int32_t canvas_height,
                                                 const QRectF& target_screen_rect,
                                                 int32_t& tx_min, int32_t& tx_max,
                                                 int32_t& ty_min, int32_t& ty_max) {
    if (canvas_width <= 0 || canvas_height <= 0) {
        tx_min = tx_max = ty_min = ty_max = 0;
        return;
    }

    QRectF s_rect = (target_screen_rect.isValid() && !target_screen_rect.isEmpty())
                        ? target_screen_rect
                        : QRectF(0, 0, viewport_size.width(), viewport_size.height());

    Vec2 sc(viewport_size.width() * 0.5, viewport_size.height() * 0.5);
    Vec2 c0 = view_state.ScreenToCanvas(Vec2(s_rect.left(), s_rect.top()), sc, canvas_width, canvas_height);
    Vec2 c1 = view_state.ScreenToCanvas(Vec2(s_rect.right(), s_rect.top()), sc, canvas_width, canvas_height);
    Vec2 c2 = view_state.ScreenToCanvas(Vec2(s_rect.left(), s_rect.bottom()), sc, canvas_width, canvas_height);
    Vec2 c3 = view_state.ScreenToCanvas(Vec2(s_rect.right(), s_rect.bottom()), sc, canvas_width, canvas_height);

    double min_x = std::min({c0.x, c1.x, c2.x, c3.x});
    double max_x = std::max({c0.x, c1.x, c2.x, c3.x});
    double min_y = std::min({c0.y, c1.y, c2.y, c3.y});
    double max_y = std::max({c0.y, c1.y, c2.y, c3.y});

    int32_t max_tx = (canvas_width - 1) / Tile::SIZE;
    int32_t max_ty = (canvas_height - 1) / Tile::SIZE;
    tx_min = std::clamp(static_cast<int32_t>(std::floor(min_x / Tile::SIZE)), 0, max_tx);
    tx_max = std::clamp(static_cast<int32_t>(std::ceil(max_x / Tile::SIZE)), 0, max_tx);
    ty_min = std::clamp(static_cast<int32_t>(std::floor(min_y / Tile::SIZE)), 0, max_ty);
    ty_max = std::clamp(static_cast<int32_t>(std::ceil(max_y / Tile::SIZE)), 0, max_ty);
}

void CanvasOverlayRenderer::GetVisibleTileBounds(const ViewState& view_state, QSizeF viewport_size,
                                                 int32_t canvas_width, int32_t canvas_height,
                                                 int32_t& tx_min, int32_t& tx_max,
                                                 int32_t& ty_min, int32_t& ty_max) {
    GetVisibleTileBounds(view_state, viewport_size, canvas_width, canvas_height, QRectF(), tx_min, tx_max, ty_min, ty_max);
}

bool CanvasOverlayRenderer::NeedsSmoothFilter(const ViewState& view_state) noexcept {
    if (std::abs(view_state.rotation_rad) > kRotationEpsilon) {
        return true;
    }
    if (std::abs(view_state.zoom - 1.0) < kExactZoomEpsilon) {
        return false;
    }
    if (view_state.zoom < 1.0) {
        return true;
    }
    return view_state.zoom < kPixelGridZoomThreshold;
}

void CanvasOverlayRenderer::DrawTiledCanvas(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                            const ViewState& view_state, QSizeF viewport_size,
                                            int32_t canvas_width, int32_t canvas_height,
                                            const QRect& dirty_rect) {
    if (canvas_width <= 0 || canvas_height <= 0) {
        return;
    }
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    QRectF target = (dirty_rect.isValid() && !dirty_rect.isEmpty())
                        ? QRectF(dirty_rect)
                        : QRectF(0, 0, viewport_size.width(), viewport_size.height());
    GetVisibleTileBounds(view_state, viewport_size, canvas_width, canvas_height, target, tx_min, tx_max, ty_min, ty_max);
    DrawTiledCanvas(painter, tile_cache, tx_min, tx_max, ty_min, ty_max, NeedsSmoothFilter(view_state));
}

void CanvasOverlayRenderer::DrawBackground(QPainter& painter, const Canvas& canvas, const QImage& composite_image) {
    DrawPaper(painter, canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(0, 0, composite_image);
}

QColor CanvasOverlayRenderer::WorkspaceColor() {
    return LiveTheme::Tone(QColor(50, 50, 50));
}

void CanvasOverlayRenderer::PaintCanvasContent(QPainter& painter,
                                               const std::unordered_map<uint64_t, QImage>& tile_cache,
                                               const Canvas& canvas, const ViewState& view_state,
                                               QSizeF viewport_size, const QRect& dirty_rect) {
    const QRect full_rect(0, 0, static_cast<int>(viewport_size.width()),
                          static_cast<int>(viewport_size.height()));
    const QRect target = (dirty_rect.isValid() && !dirty_rect.isEmpty()) ? dirty_rect : full_rect;
    if (PaintRightAngleView(painter, tile_cache, canvas, view_state, viewport_size, target)) return;

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // O fundo do espaço de trabalho é pintado em coordenadas de TELA, antes de
    // aplicar a transformação de visão — `target` também está em tela.
    painter.fillRect(target, WorkspaceColor());

    painter.save();
    painter.translate(viewport_size.width() * 0.5 + view_state.pan.x,
                      viewport_size.height() * 0.5 + view_state.pan.y);
    painter.rotate(RadToDeg(view_state.rotation_rad));
    painter.scale(view_state.zoom, view_state.zoom);
    if (view_state.flip_horizontal) {
        painter.scale(-1.0, 1.0);
    }
    painter.translate(-canvas.Width() * 0.5, -canvas.Height() * 0.5);
    SnapTranslationToWholePixels(painter);

    DrawPaper(painter, canvas, view_state.grayscale_view);

    // Tiled Blit com isolamento de recorte aos limites da folha (Invariante I6).
    // IntersectClip, não ReplaceClip: o chamador pode ter restringido a pintura
    // a uma região (o repaint direto de PaintCanvasContent no widget já chega
    // com o recorte do evento), e setClipRect substituiria esse recorte,
    // fazendo os ladrilhos escaparem dele. Ao pintar num widget o QPaintEngine
    // ainda segurava o recorte do evento por baixo; numa QImage não há essa
    // rede de segurança.
    painter.save();
    painter.setClipRect(QRect(0, 0, canvas.Width(), canvas.Height()), Qt::IntersectClip);
    if (view_state.grayscale_view) {
        // F28: converte so as imagens que vao para a tela. O cache de ladrilhos e a
        // composicao canonica continuam intocados (I6) — nada e escrito no documento.
        int32_t tx_min = 0;
        int32_t tx_max = 0;
        int32_t ty_min = 0;
        int32_t ty_max = 0;
        GetVisibleTileBounds(view_state, viewport_size, canvas.Width(), canvas.Height(), target,
                             tx_min, tx_max, ty_min, ty_max);
        std::unordered_map<uint64_t, QImage> display_tiles;
        for (int32_t ty = ty_min; ty <= ty_max; ++ty) {
            for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
                const auto it = tile_cache.find(MakeTileKey(tx, ty));
                if (it != tile_cache.end()) {
                    display_tiles.emplace(it->first, DesaturateImage(it->second));
                }
            }
        }
        DrawTiledCanvas(painter, display_tiles, tx_min, tx_max, ty_min, ty_max,
                        NeedsSmoothFilter(view_state));
    } else {
        DrawTiledCanvas(painter, tile_cache, view_state, viewport_size,
                        canvas.Width(), canvas.Height(), target);
    }
    DrawTileSeams(painter, tile_cache, canvas, view_state, viewport_size, target);
    painter.restore();

    painter.restore();
}

void CanvasOverlayRenderer::DrawCrop(QPainter& painter, const Canvas& canvas, const CropTool& crop_tool) {
    RectI cr = crop_tool.SelectionRect();
    painter.fillRect(QRect(0, 0, canvas.Width(), cr.y0), QColor(0, 0, 0, 120));
    painter.fillRect(QRect(0, cr.y1, canvas.Width(), canvas.Height() - cr.y1), QColor(0, 0, 0, 120));
    painter.fillRect(QRect(0, cr.y0, cr.x0, cr.Height()), QColor(0, 0, 0, 120));
    painter.fillRect(QRect(cr.x1, cr.y0, canvas.Width() - cr.x1, cr.Height()), QColor(0, 0, 0, 120));
    painter.setPen(ScreenPen(QColor(74, 144, 226), kCropFramePenPx, Qt::DashLine));
    painter.drawRect(QRect(cr.x0, cr.y0, cr.Width(), cr.Height()));
}

namespace {

constexpr double kDashedGuideStrokeWidth = 1.5;
// Opacidade da seleção existente enquanto uma nova forma é somada/subtraída dela
constexpr double kCombineBaseSelectionOpacity = 0.45;

// Traço de seleção estilo SAI: linha branca contínua com tracejado preto por cima.
// Caneta cosmética: 1 px de tela e tracejado constante em qualquer zoom.
constexpr qreal kMarchingAntsDash = 4;

struct SelectionOutlineCache {
    uint64_t revision = 0;
    QPainterPath path;
};

const QPainterPath& CachedOutlinePath(const Selection& sel) {
    // Uma entrada basta: Revision() é único entre seleções e só a seleção do documento ativo é desenhada.
    static SelectionOutlineCache cache;
    if (cache.revision != sel.Revision()) {
        QPainterPath path;
        for (const auto& contour : BuildSelectionContours(sel)) {
            path.moveTo(contour.front().x, contour.front().y);
            for (size_t i = 1; i < contour.size(); ++i) {
                path.lineTo(contour[i].x, contour[i].y);
            }
        }
        cache.path = std::move(path);
        cache.revision = sel.Revision();
    }
    return cache.path;
}

void DrawMarchingAnts(QPainter& painter, const QPainterPath& path) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);

    QPen base(Qt::white);
    base.setCosmetic(true);
    painter.setPen(base);
    painter.drawPath(path);

    QPen dashes(Qt::black);
    dashes.setCosmetic(true);
    dashes.setDashPattern({kMarchingAntsDash, kMarchingAntsDash});
    painter.setPen(dashes);
    painter.drawPath(path);

    painter.restore();
}

// Modo "Colorida" do painel da ferramenta: véu translúcido por baixo do contorno.
const QColor kSelectionFillColor(0, 130, 255, 55);

// O contorno segue as bordas dos pixels, então preenchê-lo com a regra par-ímpar (padrão do
// QPainterPath) cobre exatamente os pixels selecionados, inclusive furos, sem imagem extra.
void DrawSelectionFill(QPainter& painter, const Selection& sel) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillPath(CachedOutlinePath(sel), kSelectionFillColor);
    painter.restore();
}

void DrawCommittedSelection(QPainter& painter, const Selection& sel, bool filled) {
    if (filled) {
        DrawSelectionFill(painter, sel);
    }
    DrawMarchingAnts(painter, CachedOutlinePath(sel));
}

void DrawPreviewShape(QPainter& painter, const QPainterPath& path, bool filled) {
    if (filled) {
        painter.fillPath(path, kSelectionFillColor);
    }
    DrawMarchingAnts(painter, path);
}

} // namespace

void CanvasOverlayRenderer::DrawSelection(QPainter& painter, const Canvas& canvas, const SelectionTool& tool, ToolId active_tool,
                                          bool filled) {
    const Selection& sel = canvas.GetSelection();
    const bool combining = tool.IsActive() && tool.CombineMode() != SelectionCombineMode::Replace;

    if (combining && sel.HasSelection()) {
        painter.save();
        painter.setOpacity(kCombineBaseSelectionOpacity);
        DrawCommittedSelection(painter, sel, filled);
        painter.restore();
    }

    if (const auto preview = BuildSelectionPreviewPath(tool, active_tool)) {
        DrawPreviewShape(painter, *preview, filled);
        return;
    }
    if (DrawSelectionBrushPreview(painter, tool, active_tool, kSelectionFillColor)) {
        return;
    }

    if (combining || !sel.HasSelection()) {
        return;
    }
    DrawCommittedSelection(painter, sel, filled);
}

void CanvasOverlayRenderer::DrawLassoPreview(QPainter& painter, const std::vector<Vec2>& points) {
    if (points.size() < 2) {
        return;
    }
    QPolygonF poly;
    poly.reserve(static_cast<qsizetype>(points.size()));
    for (const auto& pt : points) {
        poly << QPointF(pt.x, pt.y);
    }
    QPainterPath preview;
    preview.addPolygon(poly);
    preview.closeSubpath();
    DrawPreviewShape(painter, preview, /*filled=*/false);
}

void CanvasOverlayRenderer::DrawGradientLine(QPainter& painter, Vec2 start, Vec2 end, bool radial) {
    painter.setPen(ScreenPen(QColor(255, 200, 0), kGradientLinePenPx, Qt::SolidLine));
    painter.drawLine(QPointF(start.x, start.y), QPointF(end.x, end.y));
    if (radial) {   // até onde o degradê vai; daí para fora é a última cor
        const double radius = (end - start).Length();
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(start.x, start.y), radius, radius);
    }
    painter.setBrush(QColor(255, 200, 0));
    painter.drawEllipse(QPointF(start.x, start.y), 3, 3);
    painter.drawEllipse(QPointF(end.x, end.y), 3, 3);
}

void CanvasOverlayRenderer::DrawStraightLineGuide(QPainter& painter, Vec2 p0, Vec2 p1) {
    painter.setPen(ScreenPen(QColor(74, 144, 226, 220), kDashedGuideStrokeWidth, Qt::DashLine));
    painter.drawLine(QPointF(p0.x, p0.y), QPointF(p1.x, p1.y));
}

void CanvasOverlayRenderer::DrawBrushCursor(QPainter& painter, double zoom, Vec2 cursor_pos, double brush_size,
                                            bool erases) {
    double r = brush_size * 0.5;
    double iz = 1.0 / std::max(0.01, zoom);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(30, 30, 30, 160), iz * 2.0));
    painter.drawEllipse(QPointF(cursor_pos.x, cursor_pos.y), r, r);
    QPen ring(QColor(255, 255, 255, 220), iz);
    if (erases) {
        ring.setDashPattern({kEraseRingDashPx, kEraseRingDashPx});
    }
    painter.setPen(ring);
    painter.drawEllipse(QPointF(cursor_pos.x, cursor_pos.y), r, r);
    painter.drawPoint(QPointF(cursor_pos.x, cursor_pos.y));
}

QImage CanvasOverlayRenderer::CreateThumbnailImage(const std::unordered_map<uint64_t, QImage>& tile_cache,
                                                   int32_t canvas_width, int32_t canvas_height,
                                                   int max_w, int max_h) {
    if (canvas_width <= 0 || canvas_height <= 0) {
        return QImage();
    }
    double scale = std::min(static_cast<double>(max_w) / canvas_width, static_cast<double>(max_h) / canvas_height);
    int tw = std::max(1, static_cast<int>(std::round(canvas_width * scale)));
    int th = std::max(1, static_cast<int>(std::round(canvas_height * scale)));

    QImage thumb(tw, th, QImage::Format_ARGB32_Premultiplied);
    thumb.fill(Qt::transparent);
    QPainter tp(&thumb);
    tp.scale(scale, scale);
    for (const auto& [key, img] : tile_cache) {
        int32_t tx = SparseGrid::KeyToTileX(key);
        int32_t ty = SparseGrid::KeyToTileY(key);
        tp.drawImage(tx * Tile::SIZE, ty * Tile::SIZE, img);
    }
    return thumb;
}

} // namespace Draw
