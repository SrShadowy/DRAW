#pragma once

// Janelinha solta com um ou mais painéis: por cima do desenho ou, na janela própria, onde o sistema
// deixar (outro monitor). Só mostra e avisa; quem muda a interface é a LiveShell.

#include "interface_spec.hpp"
#include "zone_frame.hpp"
#include <QFrame>
#include <QTimer>

class QVBoxLayout;

namespace Draw::Zones {

class PanelStack;
class PieceBank;

class FloatFrame : public QFrame {
    Q_OBJECT

public:
    FloatFrame(PieceBank& bank, bool own_window, QWidget* parent);

    void SetContents(const FloatingGroup& group, const InterfaceSpec& spec);
    // Devolve os painéis ao banco.
    void Clear();
    void PlaceAt(const QRect& rect);   // sem avisar que mudou

    [[nodiscard]] bool OwnWindow() const noexcept { return own_window_; }
    [[nodiscard]] QStringList Ids() const;
    [[nodiscard]] const std::vector<ZoneFrame::ShownPiece>& Pieces() const noexcept { return shown_; }

signals:
    void gripMade(QWidget* grip, const QString& id);
    void floatRequested(const QString& id);
    void closeRequested(const QString& id);
    void menuRequested(const QString& id, const QPoint& global_pos);
    void heightsChanged(const PanelHeights& heights);
    void placeChanged(const QRect& rect);
    void windowToggled();
    void returnRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] QWidget* MakeBar();
    void PlaceMaybeChanged();

    PieceBank& bank_;
    bool own_window_;
    QWidget* content_ = nullptr;
    QVBoxLayout* column_ = nullptr;
    PanelStack* stack_ = nullptr;
    std::vector<ZoneFrame::ShownPiece> shown_;
    std::vector<QPointer<QWidget>> borrowed_;
    QTimer settled_;       // mover e esticar mandam muitos avisos; vale o lugar em que parou
    QRect known_;          // o último lugar posto ou avisado
};

} // namespace Draw::Zones
