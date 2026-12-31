#pragma once

// As opções da ferramenta em uso, repetidas numa barra: as ferramentas irmãs (retângulo, laço, varinha...)
// e os ajustes que mais se mexe. Os controles de verdade continuam no painel; aqui são espelhos.

#include "../../core/base/tool_id.hpp"
#include <QColor>
#include <QPointer>
#include <QString>
#include <QWidget>
#include <vector>

class QBoxLayout;
class QComboBox;
class QLineEdit;
class QSlider;
class QToolButton;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

// A peça serve para esta ferramenta? A barra esconde a que não serve (o Tamanho na Seleção, por exemplo).
[[nodiscard]] bool PieceFitsTool(const QString& id, ToolId tool);

// Um controle do painel que a barra repete: lista de escolha ou deslizante.
struct ToolSetting {
    QString title;
    QComboBox* combo = nullptr;
    QSlider* slider = nullptr;
    QLineEdit* value = nullptr;

    bool operator==(const ToolSetting&) const = default;
};

class ToolOptions : public QWidget {
    Q_OBJECT

public:
    ToolOptions(ToolPanelWidget& panel, QWidget* parent);

    // Lado a lado (barra) ou um embaixo do outro (coluna).
    void SetSingleRow(bool single_row);

signals:
    void moreRequested();     // todas as opções, no painel
    void contentsChanged();   // mudou de tamanho: a barra precisa se arrumar

protected:
    void changeEvent(QEvent* event) override;

private:
    struct Sibling {
        QPointer<QToolButton> button;
        ToolId tool;
    };
    struct ComboMirror {
        QPointer<QComboBox> mirror;
        QComboBox* source;
    };

    void Refresh();
    void Rebuild();
    void SyncCombos();
    void PaintIcons();
    void AddSiblings();
    void AddSetting(const ToolSetting& setting);
    void AddSelectionButtons();
    void AddHint();
    void AddMoreButton();

    ToolPanelWidget& panel_;
    QBoxLayout* layout_ = nullptr;
    ToolId tool_ = ToolId::Pen;
    std::vector<ToolSetting> settings_;
    std::vector<Sibling> siblings_;
    std::vector<ComboMirror> combos_;
    QColor ink_;   // a cor com que os ícones foram desenhados
};

} // namespace Draw::Zones
