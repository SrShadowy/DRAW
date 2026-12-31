#pragma once

// Uma coluna de caixas de painel, com a beirada entre elas para repartir a altura. Serve às zonas da
// lateral e às janelinhas soltas.

#include "interface_spec.hpp"
#include <QObject>
#include <QPointer>
#include <vector>

class QBoxLayout;

namespace Draw::Zones {

class DragStrip;
class PanelBox;

struct PanelHeights {
    QMap<QString, int> px;
    QSet<QString> firm;   // ver InterfaceSpec::firm_heights
};
// Peso de quem ninguém mediu: da ordem de uma altura de verdade, para conviver com as medidas.
inline constexpr int kUnmeasuredHeightPx = 300;

class PanelStack : public QObject {
    Q_OBJECT

public:
    // `scrolls`: a coluna rola quando os painéis pedem mais altura do que ela tem.
    PanelStack(QBoxLayout& layout, QWidget& content, bool scrolls, QObject* parent);

    // A caixa em que ele entrou: uma nova ou, em aba, a do painel anterior.
    QWidget* Add(const QString& id, QWidget* content, const InterfaceSpec& spec);
    // Entrou outra coisa na coluna: o próximo painel não é vizinho do anterior.
    void Interrupt();
    void Clear();

signals:
    void gripMade(QWidget* grip, const QString& id);
    void floatRequested(const QString& id);
    void closeRequested(const QString& id);
    void menuRequested(const QString& id, const QPoint& global_pos);
    // O gesto terminou: alturas de cada painel da coluna.
    void heightsChanged(const PanelHeights& heights);

private:
    struct Item {
        QPointer<PanelBox> box;
        int least = 0;       // o mínimo do próprio painel
        bool firm = false;
    };
    void ApplyHeights(const std::vector<int>& heights);
    void AddStrip(PanelBox& above, DragStrip& strip);
    void Share(const PanelBox& above, int delta);
    [[nodiscard]] PanelHeights Heights() const;

    QBoxLayout& layout_;
    QWidget& content_;
    bool scrolls_;
    std::vector<Item> boxes_;
    std::vector<int> start_heights_;
    bool interrupted_ = true;
};

} // namespace Draw::Zones
