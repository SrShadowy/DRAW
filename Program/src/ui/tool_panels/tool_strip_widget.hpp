#pragma once

#include <QWidget>
#include <QToolButton>
#include <vector>
#include "tool_palette.hpp"
#include "../../core/base/types.hpp"

namespace Draw {

// Barra vertical com as categorias principais de ferramentas
class ToolStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit ToolStripWidget(QWidget* parent = nullptr);
    ~ToolStripWidget() override = default;

    [[nodiscard]] ToolCategory ActiveCategory() const noexcept {
        return active_category_;
    }

    void SetActiveCategory(ToolCategory cat);
    void SetActiveTool(ToolId id);
    // Modo vetorial (camada Linework ativa): mostra só Linework + ferramentas neutras (navegação,
    // conta-gotas). Modo raster: tudo menos Linework.
    void SetVectorMode(bool vector_mode);
    void SetColors(Color32 primary, Color32 secondary, bool transparent = false) noexcept {
        (void)primary; (void)secondary; (void)transparent;
    }

signals:
    void categorySelected(ToolCategory cat);
    void toolSelected(ToolId id);

private:
    struct StripButtonInfo {
        ToolCategory category;
        ToolId default_tool;
        QString tooltip;
        QToolButton* button = nullptr;
    };

    ToolCategory active_category_ = ToolCategory::Pen;
    std::vector<StripButtonInfo> buttons_;

    void SetupUI();
    void UpdateButtonStyles();
};

} // namespace Draw
