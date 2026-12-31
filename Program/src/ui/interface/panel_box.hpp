#pragma once

// Um painel com o nome em cima; juntando outro, os nomes viram abas. Cada nome é por onde se arrasta
// aquele painel.

#include <QStringList>
#include <QWidget>
#include <utility>
#include <vector>

class QHBoxLayout;
class QStackedWidget;
class QToolButton;

namespace Draw::Zones {

// O alfinete de quem está em volta: sem alfinete, solta ou presa.
enum class PinState { None, Free, Held };

using TabRects = std::vector<std::pair<QString, QRect>>;

class PanelBox : public QWidget {
    Q_OBJECT

public:
    explicit PanelBox(QWidget* parent);

    // `content` continua sendo do banco: quem desmonta a caixa o devolve antes.
    void AddPanel(const QString& id, QWidget* content);
    [[nodiscard]] QStringList Panels() const;
    [[nodiscard]] QString Current() const;
    [[nodiscard]] QWidget* NameRow() const { return header_; }
    // Onde está cada nome, nas coordenadas de NameRow.
    [[nodiscard]] TabRects NameRects() const;
    // No cabeçalho do primeiro painel da coluna.
    void SetPin(PinState state, const QString& hint);

signals:
    void pinToggled();
    void gripMade(QWidget* grip, const QString& id);
    void floatRequested(const QString& id);
    void closeRequested(const QString& id);
    void menuRequested(const QString& id, const QPoint& global_pos);

protected:
    void changeEvent(QEvent* event) override;

private:
    struct Tab {
        QString id;
        QToolButton* button;
        QWidget* content;
    };
    void Select(int index);
    void ApplyStyle();
    void PaintPin();

    QWidget* header_ = nullptr;
    QHBoxLayout* names_ = nullptr;
    QToolButton* detach_ = nullptr;
    QToolButton* close_ = nullptr;
    QToolButton* pin_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    std::vector<Tab> tabs_;
};

} // namespace Draw::Zones
