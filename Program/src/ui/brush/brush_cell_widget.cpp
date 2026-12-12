#include "brush_cell_widget.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include <QPainter>
#include <QFont>

namespace Draw {

BrushCellWidget::BrushCellWidget(ToolId tool_id,
                                 int preset_idx,
                                 const QString& display_name,
                                 const QIcon& icon,
                                 bool is_selection_tool,
                                 bool is_selected,
                                 QWidget* parent)
    : QWidget(parent),
      tool_id_(tool_id),
      preset_idx_(preset_idx),
      display_name_(display_name),
      icon_(icon),
      is_selection_tool_(is_selection_tool),
      is_selected_(is_selected) {
    setFixedHeight(Theme::Active().metrics.panel.brush_cell_height_px);
    setMinimumWidth(40);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_Hover, true);
    setCursor(Qt::PointingHandCursor);
}

void BrushCellWidget::SetSelected(bool sel) {
    if (is_selected_ != sel) {
        is_selected_ = sel;
        update();
    }
}

void BrushCellWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const ThemeSpec& spec = Theme::Active();
    const auto& sh = spec.metrics.shape;
    const ThemeProject::ToolPanelTheme::BrushCellColors cell_colors =
        ThemeProject::ToolPanelTheme::CellPaintColors(
            is_selected_, underMouse(), is_selection_tool_, spec);

    const int w = width();
    const int h = height();
    const qreal pen_width = is_selected_ ? sh.border_active_px : static_cast<qreal>(sh.border_thin_px);
    const qreal radius = static_cast<qreal>(sh.radius_xs_px);

    // 1. Fundo e Borda do Cartão de Pincel (Estilo SAI 2 Compacto)
    p.setBrush(cell_colors.background);
    p.setPen(QPen(cell_colors.border, pen_width));
    p.drawRoundedRect(QRectF(0.5, 0.5, w - 1.0, h - 1.0), radius, radius);

    // 2. Rótulo de Nome no Canto Superior Esquerdo
    QFont font = this->font();   // família do tema; "Segoe UI" fixo caía numa fonte bitmap no Wine
    font.setPointSize(7);
    font.setBold(is_selected_);
    p.setFont(font);
    p.setPen(cell_colors.label_text);
    // F40: o nome inteiro do preset pode não caber; corta com "..." em vez de vazar da célula.
    const QString label = p.fontMetrics().elidedText(display_name_, Qt::ElideRight, w - 6);
    p.drawText(QRect(3, 2, w - 6, 12), Qt::AlignLeft | Qt::AlignTop, label);

    // 3. Ícone no Canto Inferior Direito (Compacto 14x14)
    if (!icon_.isNull()) {
        icon_.paint(&p, w - 16, h - 16, 14, 14);
    }
}

void BrushCellWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit cellClicked(tool_id_, preset_idx_);
    }
    QWidget::mousePressEvent(event);
}

void BrushCellWidget::contextMenuEvent(QContextMenuEvent* event) {
    emit cellContextMenu(event->globalPos(), tool_id_, preset_idx_);
    event->accept();
}

} // namespace Draw
