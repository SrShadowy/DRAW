#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QPointF>
#include <QRect>
#include <QTimer>
#include <QWidget>

class QMouseEvent;

namespace Draw {

// Prende um painel por cima do desenho, dentro da janela do DRAW: arrasta pelo cabeçalho, encaixa nos
// cantos, estica pelas beiradas e, se a pessoa quiser, recolhe no cabeçalho quando a caneta sai.
// É um filho da janela, e não outra janela, porque no Wayland um programa não escolhe onde as
// janelas dele ficam.
class ReferenceDock : public QObject {
    Q_OBJECT

public:
    static constexpr int kCornerGapPx = 12;
    static constexpr int kSnapReachPx = 40;
    static constexpr int kEdgePx = 7;
    static constexpr int kCollapseDelayMs = 900;
    static constexpr QSize kMinSize{356, 260};   // a barra só com ícones
    static constexpr QSize kDefaultSize{400, 460};

    // O lugar é contado do canto mais perto: a janela do DRAW muda de tamanho e o painel acompanha.
    struct Place {
        Qt::Corner corner = Qt::TopRightCorner;
        QPoint gap{kCornerGapPx, kCornerGapPx};
        QSize size = kDefaultSize;
        bool keep_open = true;

        [[nodiscard]] QJsonObject ToJson() const;
        [[nodiscard]] static Place FromJson(const QJsonObject& saved);
    };

    // `body` é o que some ao recolher; `canvas` diz onde o desenho está.
    ReferenceDock(QWidget& panel, QWidget& header, QWidget& body, QWidget& host, QWidget& canvas);

    void Attach();
    void Detach();
    [[nodiscard]] bool Attached() const noexcept { return attached_; }
    [[nodiscard]] bool Collapsed() const noexcept { return collapsed_; }

    void SetPlace(const Place& place);
    [[nodiscard]] const Place& Where() const noexcept { return place_; }
    void SetKeepOpen(bool on);

signals:
    void placeChanged();   // só quando a pessoa mudou

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class Gesture { None, Move, Stretch };

    void Reflow();
    void SetCollapsed(bool on);
    void CollapseIfAway();
    [[nodiscard]] QRect Area() const;
    [[nodiscard]] QRect RectOf(const Place& place) const;
    [[nodiscard]] Place PlaceAt(const QRect& rect) const;
    [[nodiscard]] QRect Snapped(QRect rect) const;
    [[nodiscard]] Qt::Edges EdgesAt(const QPoint& pos) const;
    bool HandleMouse(QObject* watched, QEvent* event);
    bool Press(QObject* watched, const QMouseEvent& mouse);
    void Drag(const QPointF& global);
    void Drop();
    void ShowHint(const QRect& rect);

    QWidget& panel_;
    QWidget& header_;
    QWidget& body_;
    QPointer<QWidget> host_;
    QPointer<QWidget> canvas_;
    QPointer<QWidget> hint_;   // onde vai encaixar
    Place place_;
    bool attached_ = false;
    bool collapsed_ = false;
    Gesture gesture_ = Gesture::None;
    Qt::Edges edges_;
    QPointF grabbed_;
    QRect start_;
    QTimer away_;
};

// O fundo de um painel preso: cantos redondos e a borda do tema.
void PaintDockFrame(QWidget& panel);

} // namespace Draw
