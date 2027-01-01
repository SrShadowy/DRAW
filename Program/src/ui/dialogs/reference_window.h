#ifndef REFERENCE_WINDOW_H
#define REFERENCE_WINDOW_H

#include "../../core/base/types.hpp"
#include "../color/eyedropper_loupe.hpp"
#include "reference_board.hpp"
#include "reference_board_store.hpp"
#include "reference_dock.hpp"
#include "reference_grips.hpp"
#include "reference_item_bar.hpp"
#include "reference_shelf.hpp"
#include "reference_undo.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <optional>

class QDragEnterEvent;
class QDialog;
class QDropEvent;
class QMimeData;
class QMouseEvent;
class QPainter;
class QKeyEvent;
class QMenu;
class QTabBar;
class QToolButton;
class QWheelEvent;

namespace Draw {
class CanvasWidget;
class ReferenceDesk;
class ReferenceDetail;
class ReferenceNoteEditor;
}

namespace Ui {
class reference_window;
}

// F29/F60 — janela de referências desenhada em reference_window.ui. As imagens não são documento:
// não criam camada, não entram no histórico e não são exportadas. Zoom, navegação, escala e giro
// são só apresentação (I7). F60: quadro com várias imagens soltas, no espírito do PureRef.
// F69: vários quadros em abas (só o aberto fica na memória), puxadores na imagem, desfazer próprio e a
// janela presa num canto do desenho ou solta. Implementação: _boards (abas e disco), _chrome (botões,
// menus e estilo), _view (contas da vista e cor), _paint e
// _input (mouse e teclado).
class reference_window : public QWidget
{
    Q_OBJECT

public:
    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 16;
    static constexpr double kZoomStep = 1.25;
    static constexpr double kRotationStepDeg = 15;
    static constexpr double kFitMargin = 0.92;
    static constexpr double kImageGap = 24;
    static constexpr double kTurnGripGapPx = 26;      // da imagem até a bolinha de girar
    static constexpr double kDragStartPx = 3;         // antes disso é só um clique
    static constexpr int kWheelGestureMs = 600;       // giros da roda mais juntos que isto são um passo só do desfazer
    static constexpr int kSaveDelayMs = 800;

    explicit reference_window(QWidget *parent = nullptr);
    ~reference_window() override;

    // Traz o quadro guardado em `folder` e passa a guardar lá toda mudança. Sem isto, nada é gravado.
    void KeepBoardIn(const QString &folder);
    void SaveNow();

    // Deixa prender a janela por cima de `canvas`, dentro de `host`; já prende, se foi assim que ela ficou.
    void OfferDock(QWidget &host, Draw::CanvasWidget &canvas);
    void SetDocked(bool on);
    [[nodiscard]] bool IsDocked() const noexcept { return dock_ && dock_->Attached(); }
    [[nodiscard]] Draw::ReferenceDock *Dock() const noexcept { return dock_; }

    // A mesa em volta do desenho: recebe as daqui e devolve as que voltam.
    void SetDesk(Draw::ReferenceDesk &desk);
    // `item` como aparecia na tela; com `global`, só se for em cima do quadro.
    bool Receive(const Draw::ReferenceItem &item, std::optional<QPointF> global);
    [[nodiscard]] Draw::ReferenceDetail *Detail() const noexcept { return detail_; }

    // As abas. Sem KeepBoardIn há um quadro só, e elas não aparecem.
    [[nodiscard]] const Draw::ReferenceShelf *Shelf() const noexcept { return shelf_ ? &*shelf_ : nullptr; }
    void OpenBoard(size_t index);
    void NewBoard();
    void RenameBoard(size_t index, const QString &name);
    void RemoveBoard(size_t index);   // sem perguntar; quem pergunta é o menu da aba

    // SetImage troca o quadro inteiro por uma imagem centralizada (compatível com a F29).
    void SetImage(const QImage &image);
    // `at` = centro no quadro (onde a imagem foi solta); ausente = o lugar padrão de uma imagem nova.
    void AddImage(const QImage &image, std::optional<QPointF> at = std::nullopt);
    void AddImages(const QList<QImage> &images, std::optional<QPointF> at = std::nullopt);

    [[nodiscard]] bool HasImage() const noexcept { return !board_.Empty(); }
    [[nodiscard]] size_t ImageCount() const noexcept { return board_.Count(); }
    [[nodiscard]] const Draw::ReferenceBoard &Board() const noexcept { return board_; }

    [[nodiscard]] int SelectedIndex() const noexcept { return selected_; }
    void SelectImage(int index);   // -1 = nenhuma; um item selecionado vem para a frente
    void MoveImage(size_t index, const QPointF &delta_board);
    void ScaleImage(size_t index, double scale);   // em torno do próprio centro
    void RotateImage(size_t index, double degrees);
    void RemoveSelectedImage();
    void ArrangeImages();
    void AddNote();
    void Act(Draw::ReferenceAction action);   // na imagem escolhida; os botões da barrinha dela
    void Undo();
    void Redo();
    [[nodiscard]] bool CanUndo() const noexcept { return undo_.CanUndo(); }

    [[nodiscard]] double Zoom() const noexcept { return zoom_; }
    void SetZoom(double zoom);   // em torno do centro da vista
    void ZoomAt(const QPointF &view_pos, double factor);
    [[nodiscard]] double RotationDegrees() const noexcept { return rotation_deg_; }
    void SetRotationDegrees(double degrees);   // gira o quadro em torno do centro da vista
    [[nodiscard]] QPointF Pan() const noexcept { return pan_; }
    void SetPan(const QPointF &pan);
    void FitToView();
    void FitImage(size_t index);
    void ResetViewToActualSize();

    // Coordenadas do quadro (px da imagem na escala 1) e da vista (o imageView).
    [[nodiscard]] QPointF BoardPointAt(const QPointF &view_pos) const;
    [[nodiscard]] QPointF ViewPointOf(const QPointF &board_point) const;

    // Os puxadores da imagem selecionada, em coordenadas da vista.
    [[nodiscard]] std::optional<Draw::ReferenceGrips> Grips() const;

    void SetPickMode(bool on) noexcept;
    [[nodiscard]] bool IsPickMode() const noexcept { return pick_mode_; }
    // Diz se a tecla do conta-gotas temporário está segurada; sem isto, vale o Alt.
    void SetPickKeyProbe(std::function<bool(Qt::KeyboardModifiers)> probe) { pick_key_held_ = std::move(probe); }
    // A cor em uso, para a metade de baixo da lupa; sem isto, a lupa mostra só a cor nova.
    void SetCurrentColorProbe(std::function<Draw::Color32()> probe) { current_color_ = std::move(probe); }
    void SetLoupeEnabled(bool enabled);
    // Retangulo da area de imagem dentro da janela (coordenadas da propria janela).
    [[nodiscard]] QRect ImageArea() const noexcept;

    // Mesmo caminho de soltar o conta-gotas do mouse; a posicao e relativa a ImageArea().
    void PickColorAt(const QPointF &view_pos);

signals:
    void colorPicked(Draw::Color32 color);
    // A cor sob o ponteiro enquanto o conta-gotas é arrastado, como no canvas; ao soltar sai o colorPicked.
    void colorPreviewed(Draw::Color32 color);
    // O usuário ligou ou desligou o botão "Pegar cor" (SetPickMode não emite).
    void pickModeChosen(bool on);
    void windowClosed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    enum class Drag { None, Pan, Body, Corner, Turn, Crop, Scribble };
    enum class Mode { None, Crop, Scribble };   // o que o próximo arrasto faz

    void ConnectButtons();
    void DressButtons();
    void BuildTabs();
    void RefreshTabs();
    void RefreshButtons();
    void RefreshDockButtons();
    void LoadBoard();
    void ForgetGestures();
    void AskNewName(int index);
    void AskRemoveBoard(int index);
    void ShowTabMenu(const QPoint &pos);
    void ShowBoardMenu(const QPoint &pos, const QPoint &global);
    void SetMode(Mode mode);
    void RefreshItemBar();
    void EditSelected(const std::function<void(Draw::ReferenceItem &)> &change);
    void WriteNote();
    void SetNoteText(const QString &text);   // enquanto se escreve
    void StartScribble(const QPointF &pos);
    void FinishCrop();
    void SendToDesk();
    void CarryOutside(const QPointF &global);
    void FitToolbar();
    void FollowTones();   // mostra as imagens nos tons em que o desenho está
    void ShowDetail(bool on);
    void TellDetail(const QPointF &view_pos);
    void RememberPlaces();
    [[nodiscard]] Draw::ReferenceItem InView(Draw::ReferenceItem item) const;   // como aparece agora
    void PaintBoard(QPainter &painter);
    [[nodiscard]] QPixmap RenderBoard() const;
    void RepaintBoard();
    void FitRect(const QRectF &bounds);
    void StepHistory(bool back);
    void HandleWheel(QWheelEvent *wheel);
    void HandleMousePress(QMouseEvent *mouse);
    void HandleMouseMove(QMouseEvent *mouse);
    void HandleMouseRelease(QMouseEvent *mouse);
    void HandleDoubleClick(QMouseEvent *mouse);
    void HandleKey(const QKeyEvent &key);
    void StartDrag(const QPointF &pos);
    void ContinueDrag(QMouseEvent *mouse);
    bool HandleDrop(QEvent *event);
    void UpdateHoverCursor();
    void BoardChanged();
    [[nodiscard]] bool PickKeyHeld(Qt::KeyboardModifiers modifiers) const;
    [[nodiscard]] std::optional<Draw::Color32> ColorUnder(const QPointF &view_pos) const;
    void PreviewColorAt(const QPointF &view_pos);
    void ShowLoupeAt(const QPointF &view_pos);
    void HideLoupe();
    void OpenImages();
    void OpenLibrary();   // F40e
    void PasteFromClipboard();
    void DropMimeData(const QMimeData *mime, const QPointF &view_pos);
    void RotateSelectedOrBoard(double degrees);
    [[nodiscard]] QPointF ViewCenter() const noexcept;
    [[nodiscard]] QPointF PlacementForNewImage() const;

    Ui::reference_window *ui;
    Draw::ReferenceBoard board_;
    double zoom_ = 1;
    double rotation_deg_ = 0;
    QPointF pan_;
    int selected_ = -1;
    bool pick_mode_ = false;
    Drag drag_ = Drag::None;
    bool drag_moved_ = false;
    Mode mode_ = Mode::None;
    QPointer<Draw::ReferenceNoteEditor> note_editor_;   // só enquanto se escreve
    bool note_kept_ = false;                             // o desfazer desta escrita já foi guardado
    QRectF crop_;   // enquanto se arrasta, em uv da escolhida
    Draw::ReferenceItemBar *item_bar_ = nullptr;
    std::pair<qint64, QRectF> palette_of_;   // de que imagem são as cores na barrinha
    Draw::ReferenceDesk *desk_ = nullptr;
    Draw::ReferenceDetail *detail_ = nullptr;
    Draw::ReferenceDock *detail_dock_ = nullptr;
    QWidget *host_ = nullptr;
    Draw::CanvasWidget *canvas_ = nullptr;
    bool picking_ = false;                        // conta-gotas apertado
    std::optional<Draw::Color32> picking_color_;   // última cor por onde ele passou
    std::function<bool(Qt::KeyboardModifiers)> pick_key_held_;
    std::function<Draw::Color32()> current_color_;
    std::optional<Draw::Color32> color_before_pick_;   // a cor em uso quando o conta-gotas apertou
    bool loupe_enabled_ = true;
    QPointer<Draw::EyedropperLoupe> loupe_;   // filha desta janela
    std::optional<Draw::ReferenceBoardStore> store_;
    bool tones_ = false;
    QString add_text_;            // o "Adicionar" já no idioma
    QString references_folder_;   // F40e: pasta de referências (board + biblioteca)
    QPointer<QDialog> library_;   // some junto com esta janela (hideEvent)
    QTimer save_timer_;
    std::optional<Draw::ReferenceShelf> shelf_;
    Draw::ReferenceDock *dock_ = nullptr;   // filho desta janela
    Draw::ReferenceUndo undo_;
    QElapsedTimer wheel_gesture_;
    QTabBar *tabs_ = nullptr;
    QToolButton *btn_new_board_ = nullptr;
    QPixmap shown_;   // o quadro já desenhado: o canvas embaixo repinta muito mais do que ele muda
    QPointF last_screen_pos_;
    QPointF last_board_pos_;
    QPointF anchor_;              // canto parado enquanto o oposto estica
    double start_reach_ = 1;      // do canto parado até a caneta, ao apertar
    double start_value_ = 0;      // escala ou giro da imagem ao apertar
    double start_angle_ = 0;
};

#endif // REFERENCE_WINDOW_H
