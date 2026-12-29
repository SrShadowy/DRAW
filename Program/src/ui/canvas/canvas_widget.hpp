#pragma once

#include "../../brush/stroke_auto_shape.hpp"
#include "../../io/user_settings_input_io.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_brush_drag_handler.hpp"
#include "canvas_guide_handler.hpp"
#include "canvas_liquify_handler.hpp"
#include "canvas_shape_handler.hpp"
#include <QWidget>
#include <functional>
#include <QTabletEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QImage>
#include <QElapsedTimer>
#include <QTimer>
#include <memory>
#include <unordered_map>
#include "../../core/canvas/canvas.hpp"
#include "../../core/linework/linework_history.hpp"
#include "canvas_bucket_handler.hpp"
#include "../coop/coop_cursor_overlay.hpp"
#include "../coop/coop_stroke_overlay.hpp"
#include "../../brush/brush_engine.hpp"
#include "../../render/renderer.hpp"
#include "../tool_panels/tool_palette.hpp"
#include "../../tools/crop_tool.hpp"
#include "../../tools/bucket_tool.hpp"
#include "../../tools/gradient_tool.hpp"
#include "../../tools/selection_tool.hpp"
#include "../../tools/transform_tool.hpp"
#include "../../tools/move_tool.hpp"
#include "../../core/history/history_manager.hpp"
#include "../../core/history/document_transaction.hpp"
#include "../../core/canvas/view_state.hpp"
#include "../../brush/stroke_session.hpp"
#include "selection_launcher_widget.hpp"
#include "canvas_viewport_cache.hpp"
#include "canvas_dirty_tiles.hpp"
#include "canvas_perf_monitor.hpp"
#include "canvas_linework_state.hpp"
#include "canvas_eyedropper_handler.hpp"
#include "canvas_mask_overlay.hpp"

namespace Draw {

class CanvasSelectionHandler;
class CanvasDropHandler;
class CanvasNavigationHandler;
class CanvasStrokeHandler;
class CanvasRenderHandler;
class CanvasToolDispatcher;
class CanvasBusyOverlay;
class CanvasGpuSurface;

class CanvasWidget : public QWidget {
    Q_OBJECT
    friend class CanvasKeyHandler;
    friend class CanvasPointerHandler;
    friend class CanvasToolDispatcher;
    friend class CanvasSelectionHandler;
    friend class CanvasDropHandler;
    friend class CanvasNavigationHandler;
    friend class CanvasStrokeHandler;
    friend class CanvasStrokeLanding;
    friend class CanvasRenderHandler;
    friend class KeymapManager;
    friend class CanvasLineworkHandler;
    friend class CanvasBucketHandler;
    friend class CanvasAutoShapeHandler;
    friend class CanvasBrushDragHandler;
    friend class CanvasGuideHandler;
    friend class CanvasSymmetryHandler;
    friend class CanvasLiquifyHandler;
    friend class CanvasShapeHandler;
    friend class CanvasEyedropperHandler;
    friend class CanvasMaskOverlay;
    friend class LineworkOps;

public:
    explicit CanvasWidget(std::shared_ptr<Canvas> canvas, BrushEngine& brush_engine, 
                          Renderer& renderer, QWidget* parent = nullptr);
    ~CanvasWidget() override = default;
    void SetCanvas(std::shared_ptr<Canvas> canvas, std::shared_ptr<HistoryManager> history = nullptr);
    [[nodiscard]] std::shared_ptr<Canvas> GetCanvas() const noexcept { return canvas_; }
    void RecompositeAll();
    void RecompositeAppearance();
    [[nodiscard]] QImage GetThumbnailImage(int max_w = 180, int max_h = 180) const;
    [[nodiscard]] QImage CompositeImage() const {
        return GetThumbnailImage(180, 180);
    }
    [[nodiscard]] const std::unordered_map<uint64_t, QImage>& TileCache() const noexcept {
        return tile_cache_;
    }
    [[nodiscard]] HistoryManager& History() noexcept {
        if (!history_manager_) {
            history_manager_ = std::make_shared<HistoryManager>();
        }
        return *history_manager_;
    }
    [[nodiscard]] const HistoryManager& History() const noexcept {
        return *history_manager_;
    }
    [[nodiscard]] std::shared_ptr<HistoryManager> HistoryShared() const noexcept {
        return history_manager_;
    }
    [[nodiscard]] Vec2 MapScreenToCanvas(QPointF screen_pt) const;
    [[nodiscard]] Vec2 MapScreenToCanvas(QPoint screen_pt) const {
        return MapScreenToCanvas(QPointF(screen_pt));
    }
    void UpdateCompositeRect(const RectI& dirty_rect);
    void UpdateCompositeTiles(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles);
    void MarkTilesDirty(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles);
    void FlushPendingDirtyTiles();

    [[nodiscard]] ViewState& GetViewState() noexcept { return view_state_; }
    [[nodiscard]] const ViewState& GetViewState() const noexcept { return view_state_; }
    [[nodiscard]] Vec2 ViewportPan() const noexcept { return view_state_.pan; }
    void SetViewportPan(Vec2 p) noexcept { view_state_.SetPan(p); }
    [[nodiscard]] double ViewportZoom() const noexcept { return view_state_.zoom; }
    void SetViewportZoom(double z) noexcept { view_state_.SetZoom(z); }
    [[nodiscard]] double ViewportRotation() const noexcept { return view_state_.rotation_rad; }
    void SetViewportRotation(double rad) noexcept { view_state_.SetRotation(rad); }
    [[nodiscard]] bool IsHorizontalFlipped() const noexcept { return view_state_.flip_horizontal; }
    // F28: filtro so da vista; alterna invalida o cache da viewport pelo SameView.
    [[nodiscard]] bool IsGrayscaleView() const noexcept { return view_state_.IsGrayscaleView(); }
    void SetGrayscaleView(bool on);
    void ToggleHorizontalFlip() { ToggleFlip(); }
    void SetHorizontalFlipped(bool f) noexcept { view_state_.SetHorizontalFlipped(f); }
    // F11b: cada janela (principal ou flutuante) guarda a propria vista; ao migrar, reaplica e avisa.
    void ApplyViewState(const ViewState& view) {
        view_state_ = view;
        NotifyViewportChanged();
        update();
    }
    [[nodiscard]] Vec2 CanvasToScreen(Vec2 canvas_pos, Vec2 screen_center) const noexcept;
    [[nodiscard]] QRect MapCanvasRectToScreen(const RectI& canvas_rect) const;
    [[nodiscard]] QRect CalculateCursorScreenRect(QPoint screen_pt) const;
    void UpdateCursorAt(QPoint screen_pt);

    [[nodiscard]] DocumentTransaction BeginTransaction(const std::string& desc);
    void BeginStrokeTransaction();
    void CommitStrokeTransaction();
    void CropCanvas(const RectI& target);
    void ResizeCanvas(int32_t new_width, int32_t new_height, CanvasAnchor anchor, double dpi);  // F44
    void SetRecordFilePath(const std::string& path) { record_file_path_ = path; }
    [[nodiscard]] const std::string& RecordFilePath() const noexcept { return record_file_path_; }

    [[nodiscard]] CanvasPerfMonitor& PerfMonitor() noexcept { return perf_monitor_; }
    [[nodiscard]] const CanvasPerfMonitor& PerfMonitor() const noexcept { return perf_monitor_; }

    void ShowBusyOverlay(const QString& text = {});
    void HideBusyOverlay();
    [[nodiscard]] bool IsBusy() const noexcept;
    [[nodiscard]] CanvasBusyOverlay* BusyOverlay() noexcept { return busy_overlay_; }
    [[nodiscard]] CanvasGpuSurface* GpuSurface() const noexcept { return gpu_surface_; }
    [[nodiscard]] ToolId ActiveToolId() const noexcept { return active_tool_id_; }
    [[nodiscard]] bool IsTransformActive() const noexcept { return transform_tool_.IsActive(); }
    // Área de tela da linha-guia do Shift no último movimento (vazia sem guia); entra na repintura
    // seguinte para apagar a guia anterior.
    [[nodiscard]] QRect StraightGuideRepaintRect() const noexcept { return last_guide_screen_rect_; }
    [[nodiscard]] QRectF TransformBoundingBox() const { return transform_tool_.GetBoundingBox(); }

    // Draw Coop (F14/C2): grampo do traco e trava de edicoes que ainda nao sincronizam.
    // Vazio fora de sala (nada muda). Instalado pelo CoopController.
    struct CoopEditHooks {
        std::function<bool(int layer_id)> allow_stroke;   // false = o traco nem comeca
        std::function<void(int layer_id, const BrushParams& params, Color32 color,
                           const StrokePoint& first)> stroke_begin;
        std::function<void(const StrokePoint& point)> stroke_point;
        std::function<void(int layer_id, const std::unordered_map<uint64_t, TilePtr>& old_tiles)> stroke_end;
        // true = `what` ainda nao sincroniza nesta sala: a UI avisa e NAO executa.
        std::function<bool(const QString& what)> blocks_edit;
        // Linework (C3b): transacao vetorial prestes a commitar. layer_id + log de mudancas.
        std::function<void(int layer_id, const LineworkChangeLog& log)> linework_changed;
        // C4: deltas por versao (CAS) e desfazer cooperativo.
        std::function<bool()> in_session;
        std::function<void(int layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                           const std::unordered_map<uint64_t, TilePtr>& old_tiles, bool join_previous)> submit_delta;
        std::function<void()> request_undo;
        std::function<void()> request_redo;
        // Colar/soltar imagem na sala: pede a camada ao Host e envia os pixels.
        std::function<void(const std::shared_ptr<Layer>& content)> paste_layer;
        std::function<bool(int32_t w, int32_t h, CanvasAnchor anchor, double dpi)> resize_canvas;   // F44d: só no anfitrião
        std::function<void()> layers_changed;   // a UI mudou a estrutura fora do painel
    };
    void SetCoopEditHooks(CoopEditHooks hooks) { coop_hooks_ = std::move(hooks); }
    // Tiles que o traco em andamento ja pintou (vivo durante o traco; ver CoopSession::TrackLocalStroke).
    // Com simetria são os retratos do gesto inteiro (original e cópias, F41f).
    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& LiveStrokeOldTiles() const noexcept;
    [[nodiscard]] StrokeCopies LiveStrokeCopies() const;   // cópias da simetria do traço em andamento
    // O estabilizador ainda está alcançando a caneta (o timer de catch-up segue pintando)?
    [[nodiscard]] bool StrokeCatchingUp() const noexcept {
        return brush_engine_.IsInStroke() && brush_engine_.HasPendingCatchUp();
    }
    [[nodiscard]] bool CoopBlocksEdit(const QString& what) const {
        return coop_hooks_.blocks_edit && coop_hooks_.blocks_edit(what);
    }
    [[nodiscard]] bool CoopInSession() const {
        return coop_hooks_.in_session && coop_hooks_.in_session();
    }
    [[nodiscard]] bool CoopCanResize() const { return static_cast<bool>(coop_hooks_.resize_canvas); }
    [[nodiscard]] bool CoopCanEditActive() const;
    // Mover e transformar valem também na camada Linework.
    [[nodiscard]] bool CoopCanMoveActive() const;
    // Depois de gravar o passo: manda à sala os traços que ele mudou.
    void CoopSubmitLineworkOfLastStep() const;
    void CoopSubmitTransaction(const DocumentTransaction& tx) const;
    // Envia tiles alterados (antes -> agora). O que saiu do canvas e descartado nos dois lados,
    // porque o Host recusaria o delta inteiro. join_previous (F39d): mesmo gesto do envio anterior.
    // `plane`: a camada ou a máscara dela (coop_plane.hpp).
    bool CoopSubmitTiles(int plane, const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                         bool join_previous = false) const;
    // Mover: compara a camada com a copia de antes (Moves: várias camadas num gesto só, F39d).
    bool CoopSubmitMove(int plane, const SparseGrid& before, bool join_previous = false) const;
    void CoopSubmitMoves(const std::vector<std::pair<int, SparseGrid>>& before) const;
    void CoopPasteLayer(const std::shared_ptr<Layer>& content) const;
    // Draw Coop (F14/C1): cursores dos outros participantes.
    [[nodiscard]] CoopCursorOverlay& CoopCursors() noexcept { return coop_cursors_; }
    // Draw Coop (F14/C2b): preview ao vivo de tracos remotos.
    [[nodiscard]] CoopStrokeOverlay& CoopStrokes() noexcept { return coop_strokes_; }
    // F48 (fora de slots: o moc não devolve referência e geraria aviso de nodiscard).
    [[nodiscard]] const InputSettings& GetInputSettings() const noexcept { return input_settings_; }
public slots:
    void SetActiveTool(ToolId id) noexcept;
    void SetSecondaryColor(Color32 color) noexcept {
        secondary_color_ = color;
    }
    void SetGradient(const GradientPreset& gradient, GradientType type) {   // F55
        gradient_ = gradient;
        gradient_type_ = type;
    }
    void SetSelectionFilled(bool filled) {
        selection_filled_ = filled;
        update();
    }
    void SetLineworkWeight(int weight_px) noexcept {
        linework_state_.weight_px = static_cast<float>(weight_px);
    }
    void SetLineworkEraseSegment(bool on) noexcept { linework_state_.erase_segment = on; }
    void SetBucketOptions(const BucketSettings& options) noexcept { bucket_options_ = options; }
    void SetWandOptions(const BucketSettings& options) noexcept { wand_options_ = options; }
    void SetAutoShapeSettings(const AutoShapeSettings& settings) noexcept { auto_shape_ = settings; }   // F26
    // F48: teclas modificadoras e botões da caneta vindos das Preferências.
    void SetInputSettings(const InputSettings& settings) noexcept { input_settings_ = settings; }
    // A tecla que a tabela dá a `function` está segurada (teclas acompanhadas pelo canvas ou os
    // modificadores do evento em `event_mods`).
    [[nodiscard]] bool ModifierHeld(ModifierFunction function,
                                    Qt::KeyboardModifiers event_mods = Qt::NoModifier) const noexcept;
    // Conta-gotas temporário segurado e não cedido à ferramenta (transformar e seleção vencem
    // quando a tecla é a mesma).
    [[nodiscard]] bool TempEyedropperHeld(Qt::KeyboardModifiers event_mods) const noexcept;
    void ExecuteCrop();
    void InvertSelection(); void SelectAll(); void Deselect();
    void ClearSelection();
    void FillSelection();
    void StartTransform();
    void StartPastedTransform(int layer_id);
    void ConfirmTransform();
    void CancelTransform();
    void Undo();
    void Redo();
    // Painel de histórico: deixa `done_steps` passos feitos, de uma vez. `shown_steps` = quantos o
    // painel mostrava como feitos (na sala, os passos são pedidos um a um ao anfitrião).
    void GoToHistoryStep(int done_steps, int shown_steps);
    void Copy();
    void Cut();
    void Paste();
    void MoveActiveLayer(int32_t dx, int32_t dy);

    void SetZoom(float zoom);
    void SetZoomAt(float zoom, QPointF screen_anchor);
    void ClampPan();
    void SetRotationDegrees(float deg);
    void SetRotation(float deg) { SetRotationDegrees(deg); }
    void SetRotationDegreesAt(float deg, QPointF screen_anchor);
    void SetRotationAt(float deg, QPointF screen_anchor) { SetRotationDegreesAt(deg, screen_anchor); }
    void ToggleFlip();
    void ToggleFlipAt(QPointF screen_anchor);
    [[nodiscard]] QPointF ViewAnchor() const;
    // Gira ou espelha só a vista, como ela aparece na tela, em passos de 90°; e volta ao normal.
    void ReorientView(CanvasOrientation op, QPointF screen_anchor);
    void ResetViewOrientation(QPointF screen_anchor);
    void SetPan(float cx, float cy);
    void RotateCCW();
    void RotateCW();
    void ZoomIn();
    void ZoomOut();
    void ZoomReset() {
        view_state_.SetPan(Vec2(0.0, 0.0));
        SetZoom(1.0f);
    }
    void RotateReset() {
        SetRotation(0.0f);
    }

signals:
    void strokeUpdated();
    void strokeFinished();
    void compositeUpdated(const QImage& composite);
    void viewportChanged(float zoom, float rotation, const QPointF& center, const QSizeF& view_size, bool flipped);
    void cursorMoved(int x, int y, float pressure);
    void colorPicked(Color32 color);
    // Conta-gotas arrastando: a cor ao vivo. Só ao soltar sai o colorPicked (a cor escolhida).
    void colorPreviewed(Color32 color);
    void canvasCropped();
    void historyChanged();
    void groupShortcutRequested();
    void brushParamsChanged(const BrushParams& params);
    // F48: botão lateral da caneta configurado como atalho (id estável do registro).
    void penShortcutRequested(const QString& action_key);
    // F48: botão lateral configurado como borracha enquanto segura (true ao apertar, false ao soltar).
    void penEraserHoldChanged(bool held);
    // F41c/F41d: o tipo da guia mudou pelo canvas (ferramenta Régua ou atalho de ligar/desligar).
    void guideKindChanged(GuideKind kind);
    void symmetryChanged(const SymmetrySettings& settings);   // F41e
    // F22: dá para ajustar a intensidade da sessão de liquify? E em quanto ela está (0 a 1).
    void liquifyAdjustChanged(bool available, double amount);
    // Clique com o botão direito (sem arrastar) no canvas: a janela abre o menu de contexto.
    void canvasContextMenuRequested(const QPoint& global_pos);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void UpdateCursorShape();
    void NotifyViewportChanged();
    void ProcessStrokeInput(Vec2 screen_pos, double pressure, double tilt, double azimuth, double timestamp = 0.0);
    void OnCatchUpTimer();
    void InjectAirbrushInput();
    void UpdateSelectionLauncher();
    void ApplyHistorySteps(int steps);   // negativo = desfazer
    void RecordSelectionHistory(const Selection& before, const std::string& description);  // no-op se igual

    // --- Cache de viewport -------------------------------------------------
    // O conteúdo do documento (fundo + papel + ladrilhos) é mantido em resolução
    // de tela para hover ultra-rápido fora do traço (0.05 ms).
    CanvasViewportCache viewport_cache_;
    CanvasPerfMonitor perf_monitor_;

    std::shared_ptr<Canvas> canvas_;
    BrushEngine& brush_engine_;
    Renderer& renderer_;

    ViewState view_state_;
    std::unordered_map<uint64_t, QImage> tile_cache_;
    PendingDirtyTiles pending_dirty_tiles_;
    std::set<std::pair<int32_t, int32_t>> offscreen_dirty_tiles_;
    void UpdateOffscreenVisibleTiles();
    ToolId active_tool_id_ = ToolId::Pen;
    Color32 secondary_color_{255, 255, 255, 255};

    QTimer catch_up_timer_;
    // F19 — airbrush com o mouse parado: último ponto cru do traço e há quanto tempo chegou.
    struct StrokeInputSample {
        Vec2 screen_pos;
        double pressure = 1;
        double tilt{};
        double azimuth{};
        double timestamp{};
    };
    StrokeInputSample last_stroke_input_;
    QElapsedTimer last_stroke_input_clock_;

    CropTool crop_tool_;
    SelectionTool selection_tool_;
    TransformTool transform_tool_;
    MoveTool move_tool_;
    std::shared_ptr<HistoryManager> history_manager_;
    SelectionLauncherWidget* selection_launcher_ = nullptr;
    CanvasBusyOverlay* busy_overlay_ = nullptr;
    CanvasGpuSurface* gpu_surface_ = nullptr;   // F64b: nullptr = o canvas pinta a si mesmo

    Vec2 gradient_start_{0, 0};
    Vec2 gradient_end_{0, 0};
    bool is_gradient_dragging_ = false;
    GradientPreset gradient_ = FactoryGradients().front();   // F55
    GradientType gradient_type_ = GradientType::Linear;

    bool is_mouse_drawing_ = false;
    bool is_panning_ = false;
    QPoint last_pan_pos_;
    // Clique com o direito: o menu abre no soltar, e um arrasto cancela. O evento de contexto da
    // plataforma é engolido em `contextMenuEvent` para não abrir dois menus. Começa cancelado:
    // só uma pressão (fora de traço) abre a porta para o menu.
    QPoint context_click_pos_;
    bool context_click_cancelled_ = true;

    enum class NavMode { None, Pan, Zoom, Rotate, Eyedropper, BrushAdjust };
    NavMode active_nav_mode_ = NavMode::None;
    QPoint nav_start_pos_;
    double nav_start_val_ = 0.0;
    Vec2 nav_start_pan_{0.0, 0.0};
    CanvasEyedropperState eyedropper_;   // conta-gotas em andamento e a lupa dele
    BrushDragState brush_drag_;    // F36c: Ctrl+Alt + arrastar (NavMode::BrushAdjust)
    CanvasGuideState guide_state_; // F41c/F41d: régua e perspectiva (da vista, I7)
    MaskViewState mask_view_;      // F25: como a máscara aparece na tela (da vista, I7)
    CanvasShapeState shape_;       // F54: arraste e opções das formas
    CanvasLiquifyState liquify_;   // F22: sessão de liquify e opções do pincel
    bool is_ctrl_held_ = false;

    InputSettings input_settings_;   // F48
    // F45: a caneta já chegou como tablet; o mouse que ela gerar em seguida é cópia e é ignorado.
    bool tablet_seen_ = false;
    // F48: o gesto atual começou num botão lateral da caneta.
    enum class PenButtonGesture : uint8_t { None, Swallow, Navigation, Eraser };
    PenButtonGesture pen_button_gesture_ = PenButtonGesture::None;
    bool has_last_stroke_point_ = false;
    Vec2 last_stroke_point_{0, 0};
    bool is_shift_held_ = false;
    bool is_alt_held_ = false;   // F48: Alt pode ser a tecla de qualquer função da tabela
    bool is_space_held_ = false;
    std::vector<std::pair<int, SparseGrid>> coop_move_before_;   // planos antes do arrasto (so na sala)
    bool selection_filled_ = false;
    BucketSettings bucket_options_;   // F23b: opções do balde (painel da ferramenta)
    BucketSettings wand_options_ = DefaultWandSettings();     // F23f: opções da varinha
    BucketGestureState bucket_gesture_;   // F23e: arrastar/laço do balde em andamento
    AutoShapeSettings auto_shape_;                 // F26
    std::vector<StrokePoint> auto_shape_points_;   // F26: pontos do traço em andamento
    AutoShapeHint auto_shape_hint_;                // F26: aviso no overlay enquanto segura
    LineworkToolState linework_state_;
    std::function<std::vector<int>()> selected_layer_ids_;   // F39a: seleção do painel de camadas
    Vec2 cursor_canvas_pos_{0, 0};
    QRect last_cursor_screen_rect_;
    QRect last_guide_screen_rect_;   // linha-guia do Shift no último quadro (para apagá-la)
    std::unique_ptr<DocumentTransaction> stroke_tx_;
    std::string record_file_path_;
    StrokeSession recorded_session_;
    CoopCursorOverlay coop_cursors_;
    CoopStrokeOverlay coop_strokes_;
    CoopEditHooks coop_hooks_;
    int coop_stroke_layer_id_ = -1;   // camada do traco em andamento (-1 = sem traco Coop)
    StrokePoint coop_last_raw_point_; // ultimo ponto bruto enviado (para replicar catch-up)
    void DrawStraightLine(Vec2 p0, Vec2 p1);
};

} // namespace Draw
