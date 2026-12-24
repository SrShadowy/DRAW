#ifndef REFERENCE_WINDOW_H
#define REFERENCE_WINDOW_H

#include "../../core/base/types.hpp"
#include "reference_board.hpp"
#include <QImage>
#include <QList>
#include <QPointF>
#include <QWidget>
#include <optional>

class QDragEnterEvent;
class QDropEvent;
class QMimeData;
class QMouseEvent;
class QPainter;
class QWheelEvent;

namespace Ui {
class reference_window;
}

// F29/F60 — janela de referências desenhada em reference_window.ui. As imagens não são documento:
// não criam camada, não entram no histórico e não são exportadas. Zoom, navegação, escala e giro
// são só apresentação (I7). F60: quadro com várias imagens soltas, no espírito do PureRef.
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
    static constexpr double kSelectionPenWidth = 2;

    explicit reference_window(QWidget *parent = nullptr);
    ~reference_window() override;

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

    [[nodiscard]] double Zoom() const noexcept { return zoom_; }
    void SetZoom(double zoom);   // em torno do centro da vista
    void ZoomAt(const QPointF &view_pos, double factor);
    [[nodiscard]] double RotationDegrees() const noexcept { return rotation_deg_; }
    void SetRotationDegrees(double degrees);   // gira o quadro em torno do centro da vista
    [[nodiscard]] QPointF Pan() const noexcept { return pan_; }
    void SetPan(const QPointF &pan);
    void FitToView();
    void ResetViewToActualSize();

    // Coordenadas do quadro (px da imagem na escala 1) e da vista (o imageView).
    [[nodiscard]] QPointF BoardPointAt(const QPointF &view_pos) const;
    [[nodiscard]] QPointF ViewPointOf(const QPointF &board_point) const;

    void SetPickMode(bool on) noexcept;
    [[nodiscard]] bool IsPickMode() const noexcept { return pick_mode_; }
    // Retangulo da area de imagem dentro da janela (coordenadas da propria janela).
    [[nodiscard]] QRect ImageArea() const noexcept;

    // Mesmo caminho do clique do mouse; a posicao e relativa a ImageArea().
    void PickColorAt(const QPointF &view_pos);

signals:
    void colorPicked(Draw::Color32 color);
    void windowClosed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void ConnectButtons();
    void PaintBoard(QPainter &painter, const QRect &area);
    void HandleWheel(QWheelEvent *wheel);
    void HandleMousePress(QMouseEvent *mouse);
    void HandleMouseMove(QMouseEvent *mouse);
    void HandleMouseRelease(QMouseEvent *mouse);
    void UpdateHoverCursor();
    void OpenImages();
    void PasteFromClipboard();
    void DropMimeData(const QMimeData *mime, const QPointF &view_pos);
    void RotateSelectedOrBoard(double degrees);
    void RefreshRemoveButton();
    [[nodiscard]] QPointF ViewCenter() const noexcept;
    [[nodiscard]] QPointF PlacementForNewImage() const;

    Ui::reference_window *ui;
    Draw::ReferenceBoard board_;
    double zoom_ = 1;
    double rotation_deg_ = 0;
    QPointF pan_;
    int selected_ = -1;
    bool pick_mode_ = false;
    bool panning_ = false;
    bool dragging_item_ = false;
    QPointF last_screen_pos_;
    QPointF last_board_pos_;
};

#endif // REFERENCE_WINDOW_H
