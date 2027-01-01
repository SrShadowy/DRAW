#pragma once

#include <QColor>
#include <QFrame>
#include <QList>
#include <functional>
#include <map>

class QAbstractButton;
class QHBoxLayout;
class QToolButton;

namespace Draw {

enum class ReferenceAction {
    Link, Pin, ToDesk, ToBoard, Detail, Mirror, Gray, Crop, Whole, Grid, Line, Overlay, Write, Front, Remove
};

// A barrinha da referência escolhida, no quadro e na mesa: só mostra o que serve para ela. Aceita a
// caneta direto, porque na mesa ela fica por cima do canvas, que pegaria o toque para um traço.
class ReferenceItemBar : public QFrame {
public:
    ReferenceItemBar(QWidget* parent, std::function<void(ReferenceAction)> chosen,
                     std::function<void(const QColor&)> color_chosen);

    // Na ordem em que aparecem; `on` são as que estão ligadas.
    void Offer(const QList<ReferenceAction>& actions, const QList<ReferenceAction>& on);
    void SetColors(const QList<QColor>& colors);
    // Acima de `item`; sem espaço, embaixo; sempre dentro de `area`.
    void PlaceNear(const QRectF& item, const QRect& area);

    [[nodiscard]] QAbstractButton* Button(ReferenceAction action) const;   // testes

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    void SetCompact(bool on);
    void AddButton(ReferenceAction action, const char* stroke, const QString& tip, bool checkable);

    std::function<void(ReferenceAction)> chosen_;
    std::function<void(const QColor&)> color_chosen_;
    std::map<ReferenceAction, QToolButton*> buttons_;
    QList<QAbstractButton*> swatches_;
    QList<QColor> colors_;
    QHBoxLayout* layout_ = nullptr;
    bool tablet_seen_ = false;
};

} // namespace Draw
