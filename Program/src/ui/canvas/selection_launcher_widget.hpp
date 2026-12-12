#pragma once

#include <QWidget>
#include <QPushButton>
#include <QHBoxLayout>
#include <QTabletEvent>

namespace Draw {

// Barra Flutuante de Seleção (Selection Launcher) inspirada no Clip Studio Paint
class SelectionLauncherWidget : public QWidget {
    Q_OBJECT

public:
    explicit SelectionLauncherWidget(QWidget* parent = nullptr);
    ~SelectionLauncherWidget() override = default;

    void UpdatePosition(const QRectF& screen_selection_rect, const QSize& parent_size);
    void SetTransformActive(bool active, bool is_skew = false);

signals:
    void fillRequested();
    void clearRequested();
    void invertRequested();
    void cropRequested();
    void deselectRequested();
    void transformRequested();
    void confirmTransformRequested();
    void cancelTransformRequested();
    void toggleSkewRequested();
    void rotateCwRequested();

protected:
    void tabletEvent(QTabletEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void HandleTabletOnButton(QPushButton* btn, QTabletEvent* event);
    [[nodiscard]] bool IgnoresMouse(QEvent* event) const;

    bool tablet_seen_ = false;   // F45: depois da caneta como tablet, o mouse dela é cópia

    QPushButton* btn_transform_ = nullptr;
    QPushButton* btn_fill_ = nullptr;
    QPushButton* btn_clear_ = nullptr;
    QPushButton* btn_invert_ = nullptr;
    QPushButton* btn_crop_ = nullptr;
    QPushButton* btn_desel_ = nullptr;

    QPushButton* btn_confirm_ = nullptr;
    QPushButton* btn_cancel_ = nullptr;
    QPushButton* btn_skew_ = nullptr;
    QPushButton* btn_rot_ = nullptr;

    QPushButton* pressed_btn_ = nullptr;
};

} // namespace Draw
