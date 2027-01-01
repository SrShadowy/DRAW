#pragma once

// Peças pequenas que não existem como widget próprio no DRAW: cada uma só repete, numa barra, um
// controle ou comando que já existe (o de verdade continua mandando).

#include <QString>
#include <QWidget>
#include <vector>

class QBoxLayout;
class QComboBox;
class QLineEdit;
class QMenuBar;
class QSlider;
class QToolButton;

namespace Draw {
class CanvasWidget;
class ColorWheelWidget;
class ToolPanelWidget;
}

namespace Draw::Zones {

// O nome do objeto de quem se entende só pelo ícone quando falta lugar na barra.
inline constexpr char kNamedButton[] = "zoneNamedButton";

[[nodiscard]] QToolButton* MakeBarButton(const QString& text, const QString& hint, QWidget* parent);
[[nodiscard]] QWidget* MakeMenuButton(QMenuBar& menu_bar, QWidget* parent);
[[nodiscard]] QWidget* MakeUndoRedo(CanvasWidget& canvas, QWidget* parent);
// Item de menu que liga e desliga, repetido num botão com um nome curto.
struct ViewSwitch {
    QString name;
    QAction* action;
};
[[nodiscard]] QWidget* MakeViewControls(CanvasWidget& canvas, const std::vector<ViewSwitch>& switches, QWidget* parent);
// Espelho de um deslizante do painel: mexer em qualquer um dos dois muda os dois.
[[nodiscard]] QWidget* MakeSliderMirror(const QString& title, QSlider& source, QLineEdit& value, QWidget* parent);
// O mesmo para uma lista de escolha: os níveis e o escolhido são os do painel.
[[nodiscard]] QWidget* MakeComboMirror(const QString& title, QComboBox& source, QWidget* parent);
// Deixa o espelho com os itens e a escolha da lista do painel, sem avisar ninguém.
void CopyChoices(const QComboBox& source, QComboBox& mirror);

class FavoriteTools;
class ColorChip;

// As ferramentas fixas em grade: quantas colunas couberem, com ou sem o nome embaixo do ícone. Numa
// coluna, os pincéis favoritos vêm depois delas.
class ToolGrid : public QWidget {
    Q_OBJECT

public:
    ToolGrid(ToolPanelWidget& panel, QWidget* parent);

    void SetNames(bool shown);
    [[nodiscard]] bool HasNames() const noexcept { return names_; }
    // Uma linha só (barra) ou a largura dada (coluna).
    void SetSingleRow(bool single_row);
    void ShowFavorites(bool shown);
    // A bolinha da cor em uso, depois de tudo; só numa coluna.
    void AddColorChip(ColorWheelWidget& wheel);
    void ShowColorChip(bool shown);
    [[nodiscard]] const FavoriteTools& Favorites() const noexcept { return *favorites_; }
    [[nodiscard]] int HeightFor(int width) const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    // Um pincel da gaveta solto aqui: numa ferramenta, muda de lista; nos favoritos, entra neles.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    [[nodiscard]] const QToolButton* ToolAt(const QPoint& pos) const;
    [[nodiscard]] bool Accepts(const QDropEvent& event) const;
    [[nodiscard]] int ToolsHeight(int columns) const;
    [[nodiscard]] int ColorHeight() const;
    [[nodiscard]] QSize Cell() const;
    [[nodiscard]] int Columns(int width) const;
    void PlaceButtons();
    void SyncActive();

    ToolPanelWidget& panel_;
    std::vector<QToolButton*> buttons_;
    FavoriteTools* favorites_ = nullptr;
    ColorChip* color_ = nullptr;
    bool color_shown_ = true;
    bool names_ = true;
    bool single_row_ = false;
};

} // namespace Draw::Zones
