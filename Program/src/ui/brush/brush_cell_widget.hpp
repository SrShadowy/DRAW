#pragma once

#include <QWidget>
#include <QIcon>
#include <QPixmap>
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
    // O que a célula mostra. A paleta troca o conteúdo e reaproveita o widget.
    struct Content {
        ToolId tool_id = ToolId::Pen;
        int preset_idx = -1;
        QString display_name;
        QIcon icon;
        bool is_selection_tool = false;
        QString preset_id;
        QString tooltip;
    };

    explicit BrushCellWidget(QWidget* parent = nullptr);

    void SetContent(const Content& content);
    [[nodiscard]] const Content& Shown() const noexcept { return content_; }
    // Interfaces por zonas (brush_cell_stroke.cpp): célula alta, com o traço do pincel no lugar do ícone.
    // Quem tem a paleta desenha o traço e o entrega; sem traço (Mão, laço...), a célula mostra o ícone.
    void UseStrokeLook();
    [[nodiscard]] bool WantsStroke() const noexcept { return stroke_look_ && stroke_state_ == Stroke::Waiting; }
    [[nodiscard]] bool ShowsStroke() const noexcept { return !stroke_.isNull(); }
    [[nodiscard]] QSize StrokeSize() const;
    void SetStroke(const QPixmap& stroke);   // vazio = não deixa traço
    void AskStroke();                        // o de agora fica até chegar o novo
    void DropStroke();                       // fora da vista: solta a imagem
    void SetSelected(bool sel);
    [[nodiscard]] bool IsSelected() const noexcept { return is_selected_; }
    [[nodiscard]] ToolId GetToolId() const noexcept { return content_.tool_id; }
    [[nodiscard]] int GetPresetIdx() const noexcept { return content_.preset_idx; }

signals:
    void strokeNeeded();   // pintada sem o traço de agora: está à vista
    void cellClicked(ToolId id, int preset_idx);
    void cellContextMenu(const QPoint& global_pos, ToolId id, int preset_idx);
    // O ponteiro entrou na célula (índice do pincel) ou saiu dela (-1).
    void presetHovered(int preset_idx);
    // F34a: soltar outro pincel sobre esta célula reordena a paleta.
    void presetDropped(const QString& preset_id, int target_idx, bool insert_before);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    enum class Stroke { Waiting, Ready };
    void PaintStrokeLook();

    Content content_;
    QPixmap stroke_;
    Stroke stroke_state_ = Stroke::Waiting;
    bool stroke_look_ = false;
    QPoint drag_start_;
    bool is_selected_ = false;
};

} // namespace Draw
