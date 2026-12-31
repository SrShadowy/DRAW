#pragma once

// Um atalho para cada pincel favorito, de qualquer ferramenta, na ordem dos favoritos. Mostra os que
// couberem; o resto abre num botão. Sem favoritos, uma estrela convida a escolher o primeiro.

#include "../brush/brush_cell_widget.hpp"
#include <QWidget>
#include <vector>

class QToolButton;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

class BrushStrip : public QWidget {
    Q_OBJECT

public:
    BrushStrip(ToolPanelWidget& panel, QWidget* parent);

    [[nodiscard]] QSize sizeHint() const override;
    // Quanto sobra na barra depois das outras peças: dentro disso, as abas não tomam o lugar dos favoritos.
    void SetRoom(int px);
    // O que uma barra solta reserva para os favoritos.
    [[nodiscard]] int ComfortableWidth() const;
    // Some sem empurrar ninguém quando a barra fica sem espaço.
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    void brushesWanted(QWidget* anchor);   // ainda sem favoritos: abre a escolha de pincéis

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void Refresh();
    [[nodiscard]] std::vector<BrushCellWidget::Content> Favorites() const;
    // Preenche os botões e diz quantos couberam.
    [[nodiscard]] int ShowFitting(const std::vector<BrushCellWidget::Content>& brushes);
    void PlaceButtons(int shown, int count);
    void ShowBrush(QToolButton& button, const BrushCellWidget::Content& brush);
    void OfferRemoval(QToolButton& button, const QPoint& pos);
    void FillMenu();
    [[nodiscard]] QToolButton* ButtonAt(size_t position);

    ToolPanelWidget& panel_;
    std::vector<QToolButton*> buttons_;   // uma por posição; as que sobram ficam escondidas
    QToolButton* more_ = nullptr;
    QToolButton* invite_ = nullptr;
    int wanted_width_ = 0;
    int room_ = 0;
};

} // namespace Draw::Zones
