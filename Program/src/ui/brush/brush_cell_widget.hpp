#pragma once

#include <QWidget>
#include <QIcon>
#include <QString>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QPoint>
#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QStringList>
#include "../tool_panels/tool_palette.hpp"

namespace Draw {

// F34d: o nome da célula em 1 ou 2 linhas. Inteiro numa linha quando cabe; senão quebra na palavra
// (ou no caractere, se a primeira palavra já não cabe) e usa a segunda linha quando a célula tem
// altura para ela, com "…" só no que ainda sobrar. A segunda linha desvia do ícone do canto.
// A altura da linha vem da métrica da fonte, não de um número fixo.
[[nodiscard]] QStringList BrushCellLabelLines(const QFontMetrics& metrics,
                                              const QString& name,
                                              int cell_width,
                                              int cell_height);

class BrushCellWidget : public QWidget {
    Q_OBJECT
public:
    BrushCellWidget(ToolId tool_id,
                    int preset_idx,
                    const QString& display_name,
                    const QIcon& icon,
                    bool is_selection_tool,
                    bool is_selected,
                    QWidget* parent = nullptr,
                    const QString& preset_id = QString());

    void SetSelected(bool sel);
    [[nodiscard]] bool IsSelected() const noexcept { return is_selected_; }
    [[nodiscard]] ToolId GetToolId() const noexcept { return tool_id_; }
    [[nodiscard]] int GetPresetIdx() const noexcept { return preset_idx_; }

signals:
    void cellClicked(ToolId id, int preset_idx);
    void cellContextMenu(const QPoint& global_pos, ToolId id, int preset_idx);
    // F34a: soltar outro pincel sobre esta célula reordena a paleta.
    void presetDropped(const QString& preset_id, int target_idx, bool insert_before);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    ToolId tool_id_;
    int preset_idx_ = -1;
    QString display_name_;
    QIcon icon_;
    QString preset_id_;
    QPoint drag_start_;
    bool is_selection_tool_ = false;
    bool is_selected_ = false;
};

} // namespace Draw
