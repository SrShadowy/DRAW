#pragma once

#include <QPixmap>
#include <QString>
#include <QWidget>

namespace Draw {

// F11b — retrato estatico de um documento cuja janela nao esta em foco.
// Existe UM CanvasWidget vivo; as demais janelas (principal ou flutuantes) mostram o ultimo
// quadro dele. Clicar pede para a janela voltar a ser a viva.
class CanvasSnapshotView : public QWidget {
    Q_OBJECT

public:
    static constexpr int kHintMarginPx = 12;

    explicit CanvasSnapshotView(QWidget* parent = nullptr);

    void SetSnapshot(const QPixmap& snapshot);
    void ClearSnapshot();
    void SetHint(const QString& hint);
    [[nodiscard]] bool HasSnapshot() const noexcept { return !snapshot_.isNull(); }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;

private:
    QPixmap snapshot_;
    QString hint_;
    bool tablet_seen_ = false;   // F45: depois da caneta como tablet, o mouse dela é cópia
};

} // namespace Draw
