#pragma once

#include <QWidget>
#include <QIcon>
#include <QString>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include "../tool_panels/tool_palette.hpp"

namespace Draw {

class BrushCellWidget : public QWidget {
    Q_OBJECT
public:
    BrushCellWidget(ToolId tool_id,
                    int preset_idx,
                    const QString& display_name,
                    const QIcon& icon,
                    bool is_selection_tool,
                    bool is_selected,
                    QWidget* parent = nullptr);

    void SetSelected(bool sel);
    [[nodiscard]] bool IsSelected() const noexcept { return is_selected_; }
    [[nodiscard]] ToolId GetToolId() const noexcept { return tool_id_; }
    [[nodiscard]] int GetPresetIdx() const noexcept { return preset_idx_; }

signals:
    void cellClicked(ToolId id, int preset_idx);
    void cellContextMenu(const QPoint& global_pos, ToolId id, int preset_idx);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    ToolId tool_id_;
    int preset_idx_ = -1;
    QString display_name_;
    QIcon icon_;
    bool is_selection_tool_ = false;
    bool is_selected_ = false;
};

} // namespace Draw
