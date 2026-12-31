#pragma once

// A janelinha de trocar de pincel: busca, tag e os pincéis da ferramenta em uso mostrados pelo traço.
// A estrela de cada um põe ou tira dos favoritos. Embaixo, os ajustes do pincel em uso.

#include "../brush/brush_cell_widget.hpp"
#include <QFrame>
#include <QHash>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <vector>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

class BrushCard : public QToolButton {
    Q_OBJECT

public:
    BrushCard(const BrushCellWidget::Content& content, bool favorite, QWidget* parent);

    [[nodiscard]] const BrushCellWidget::Content& Brush() const noexcept { return content_; }
    void SetSample(const QPixmap& sample);
    void ShowIcon();   // a ferramenta não deixa traço
    [[nodiscard]] bool IsWaiting() const noexcept { return waiting_; }
    [[nodiscard]] QRect StarRect() const;   // vazio: ferramenta fixa não entra nos favoritos

signals:
    void chosen();
    void favoriteChanged(bool favorite);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    BrushCellWidget::Content content_;
    QPixmap sample_;
    bool waiting_ = true;
    bool favorite_ = false;
};

class BrushPicker : public QFrame {
    Q_OBJECT

public:
    BrushPicker(ToolPanelWidget& panel, QWidget* parent);

    void OpenUnder(const QWidget& anchor);

    [[nodiscard]] const std::vector<BrushCard*>& Cards() const noexcept { return cards_; }

signals:
    void advancedRequested();

private:
    void MakeFilters(QLayout& layout);
    void MakeGrid(QLayout& layout);
    void MakeButtons(QLayout& layout);
    void Fill();
    void AddCard(const BrushCellWidget::Content& content);
    void DrawNextSample();

    ToolPanelWidget& panel_;
    QLineEdit* search_ = nullptr;
    QComboBox* tag_ = nullptr;
    QWidget* grid_host_ = nullptr;
    QGridLayout* grid_ = nullptr;
    QLabel* empty_ = nullptr;
    std::vector<BrushCard*> cards_;
    QHash<QString, QPixmap> samples_;   // vale enquanto está aberta: a busca não redesenha
    QTimer sampler_;   // um traço por volta do laço de eventos: a janelinha abre na hora
};

} // namespace Draw::Zones
