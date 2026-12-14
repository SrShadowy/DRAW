#include "brush_cell_widget.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include <QPainter>
#include <QFont>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kLabelSidePx = 3;        // margem do nome à esquerda e à direita
constexpr int kLabelTopPx = 2;         // margem do nome em cima
constexpr int kLabelBottomPx = 1;      // folga embaixo da última linha
constexpr int kLabelPointSize = 7;
constexpr int kIconSizePx = 14;
constexpr int kIconInsetPx = 16;       // o ícone fica a 16 px da borda direita e de baixo
constexpr int kIconGapPx = 2;          // distância do texto da 2ª linha até o ícone

// Maior prefixo de `text` que cabe em `width`: até um espaço, se houver; senão por caractere.
int FirstLineBreak(const QFontMetrics& metrics, const QString& text, int width) {
    int last_space_fit = -1;
    int last_char_fit = 0;
    for (int i = 1; i <= text.size(); ++i) {
        if (metrics.horizontalAdvance(text.left(i)) > width) {
            break;
        }
        last_char_fit = i;
        if (i < text.size() && text.at(i).isSpace()) {
            last_space_fit = i;
        }
    }
    return last_space_fit > 0 ? last_space_fit : last_char_fit;
}

} // namespace

QStringList BrushCellLabelLines(const QFontMetrics& metrics,
                                const QString& name,
                                int cell_width,
                                int cell_height) {
    const int width = std::max(0, cell_width - 2 * kLabelSidePx);
    if (metrics.horizontalAdvance(name) <= width) {
        return {name};
    }

    const int line_height = metrics.height();
    const int second_top = kLabelTopPx + metrics.lineSpacing();
    const bool two_lines = second_top + line_height + kLabelBottomPx <= cell_height;
    const int split = two_lines ? FirstLineBreak(metrics, name, width) : 0;
    if (split <= 0) {
        return {metrics.elidedText(name, Qt::ElideRight, width)};
    }

    // A 2ª linha encolhe só se descer até a altura do ícone.
    const int icon_top = cell_height - kIconInsetPx;
    const bool beside_icon = second_top + line_height > icon_top;
    const int second_width = beside_icon
        ? std::max(0, width - kIconSizePx - kIconGapPx)
        : width;
    const QString rest = name.mid(split).trimmed();
    return {name.left(split).trimmed(), metrics.elidedText(rest, Qt::ElideRight, second_width)};
}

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
    font.setPointSize(kLabelPointSize);
    font.setBold(is_selected_);
    p.setFont(font);
    p.setPen(cell_colors.label_text);
    // F34d: nome inteiro quando cabe, em até 2 linhas, "…" só no que não couber (dica tem o nome).
    const QFontMetrics metrics = p.fontMetrics();
    const QStringList lines = BrushCellLabelLines(metrics, display_name_, w, h);
    int line_top = kLabelTopPx;
    for (const QString& line : lines) {
        p.drawText(QRect(kLabelSidePx, line_top, w - 2 * kLabelSidePx, metrics.height()),
                   Qt::AlignLeft | Qt::AlignTop, line);
        line_top += metrics.lineSpacing();
    }

    // 3. Ícone no Canto Inferior Direito (Compacto 14x14)
    if (!icon_.isNull()) {
        icon_.paint(&p, w - kIconInsetPx, h - kIconInsetPx, kIconSizePx, kIconSizePx);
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
