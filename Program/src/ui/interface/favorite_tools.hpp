#pragma once

// Os pincéis favoritos embaixo das ferramentas, como na barra de sempre: um toque escolhe, arrastar muda
// a ordem (para fora, tira) e o botão direito abre o menu. Cada um aparece pelo traço dele.

#include "../brush/brush_cell_widget.hpp"
#include <QTimer>
#include <QWidget>
#include <vector>

class QToolButton;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

class FavoriteTools : public QWidget {
    Q_OBJECT

public:
    FavoriteTools(ToolPanelWidget& panel, QWidget* parent);

    // Desligados quando a interface já os mostra em outro lugar.
    void SetInUse(bool in_use);
    [[nodiscard]] bool InUse() const noexcept { return in_use_; }
    [[nodiscard]] int HeightFor(int columns) const;   // 0 = nenhum
    void Place(int columns, int cell_width);
    // Põe o pincel solto em `pos` (daqui) entre os favoritos. false = nada mudou.
    bool Receive(const QString& preset_id, const QPoint& pos);
    [[nodiscard]] std::vector<QToolButton*> Buttons() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Shortcut {
        QToolButton* button = nullptr;
        BrushCellWidget::Content brush;
        bool drawn = false;
    };
    void Refresh();
    void RedrawAll();
    void DrawNext();
    void SyncActive();
    [[nodiscard]] QToolButton* MakeButton();
    [[nodiscard]] QPixmap StrokeOf(const Shortcut& shortcut) const;
    void DragAway(const Shortcut& shortcut);
    // Na lista da barra, que mistura ferramentas e favoritos; -1 = no fim.
    [[nodiscard]] int OrderIndexAt(const QPoint& pos) const;

    ToolPanelWidget& panel_;
    std::vector<Shortcut> shortcuts_;   // um por favorito, na ordem
    QTimer drawer_;                     // um traço por volta do laço
    QPoint pressed_at_;
    int columns_ = 1;
    bool in_use_ = false;
};

} // namespace Draw::Zones
