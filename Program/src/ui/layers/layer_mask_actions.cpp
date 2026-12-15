#include "layer_mask_actions.hpp"
#include "layer_panel_widget.hpp"
#include "../../core/layers/layer_mask.hpp"
#include <QMenu>
#include <QPainter>
#include <QPixmap>

namespace Draw {

namespace {

const char* const kBlockedInRoom = "Máscara de camada";

// Cores do ícone (as mesmas dos ícones de ferramenta: tinta clara e destaque azul).
constexpr QRgb kChipInk = 0xFFD5DBE8;
constexpr QRgb kChipAccent = 0xFF38BDF8;
constexpr QRgb kChipFill = 0xFF1B1F2A;
constexpr double kChipFramePen = 1.4;
constexpr double kChipCornerRadius = 2.0;
constexpr double kChipHoleRatio = 0.28;   // raio do círculo, em fração do lado

// Depois de uma operação que deu certo: as linhas mostram a máscara e o canvas recompõe.
void Finish(LayerPanelWidget& panel) {
    panel.RefreshList();
    emit panel.layerAppearanceChanged();
}

} // namespace

void LayerMaskActions::Add(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    if (!history || !layer || panel.CoopBlocks(kBlockedInRoom)) {
        return;
    }
    if (LayerMaskOps::Add(canvas, *history, layer->Id())) {
        layer->SetMaskPaintTarget(true);   // quem cria a máscara quer pintar nela
        Finish(panel);
    }
}

void LayerMaskActions::AddFromSelection(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history,
                                        Layer* layer) {
    if (!history || !layer || panel.CoopBlocks(kBlockedInRoom)) {
        return;
    }
    if (LayerMaskOps::AddFromSelection(canvas, *history, layer->Id())) {
        Finish(panel);
    }
}

void LayerMaskActions::Remove(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    if (!history || !layer || panel.CoopBlocks(kBlockedInRoom)) {
        return;
    }
    if (LayerMaskOps::Remove(canvas, *history, layer->Id())) {
        Finish(panel);
    }
}

void LayerMaskActions::Apply(LayerPanelWidget& panel, Canvas& canvas, HistoryManager* history, Layer* layer) {
    if (!history || !layer || panel.CoopBlocks(kBlockedInRoom)) {
        return;
    }
    if (LayerMaskOps::Apply(canvas, *history, layer->Id())) {
        Finish(panel);
    }
}

void LayerMaskActions::SetPaintTarget(LayerPanelWidget& panel, Layer* layer, bool on_mask) {
    if (!layer || !layer->HasMask() || layer->PaintsOnMask() == on_mask) {
        return;
    }
    layer->SetMaskPaintTarget(on_mask);
    panel.RefreshList();
}

void LayerMaskActions::AddMenuActions(QMenu& menu, LayerPanelWidget& panel, Canvas& canvas,
                                      HistoryManager* history, Layer* layer) {
    if (!history || !layer || layer->Type() != LayerType::Raster || layer->IsLinework()) {
        return;
    }
    menu.addSeparator();
    if (!layer->HasMask()) {
        QAction* add = menu.addAction("Criar Máscara", &panel, [&panel, &canvas, history, layer]() {
            Add(panel, canvas, history, layer);
        });
        QAction* from_selection =
            menu.addAction("Criar Máscara da Seleção", &panel, [&panel, &canvas, history, layer]() {
                AddFromSelection(panel, canvas, history, layer);
            });
        add->setEnabled(LayerMaskOps::Accepts(layer));
        from_selection->setEnabled(LayerMaskOps::Accepts(layer) && canvas.GetSelection().HasSelection());
        return;
    }
    QAction* target = menu.addAction("Pintar na Máscara", &panel, [&panel, layer]() {
        SetPaintTarget(panel, layer, !layer->PaintsOnMask());
    });
    target->setCheckable(true);
    target->setChecked(layer->PaintsOnMask());
    QAction* apply = menu.addAction("Aplicar Máscara", &panel, [&panel, &canvas, history, layer]() {
        Apply(panel, canvas, history, layer);
    });
    QAction* remove = menu.addAction("Excluir Máscara", &panel, [&panel, &canvas, history, layer]() {
        Remove(panel, canvas, history, layer);
    });
    apply->setEnabled(LayerMaskOps::Accepts(layer));
    remove->setEnabled(LayerMaskOps::Accepts(layer));
}

QIcon LayerMaskActions::ChipIcon(bool paint_target, int size_px) {
    QPixmap pixmap(size_px, size_px);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor ink(paint_target ? kChipAccent : kChipInk);
    painter.setPen(QPen(ink, kChipFramePen));
    painter.setBrush(QColor(kChipFill));
    painter.drawRoundedRect(QRectF(1, 1, size_px - 2, size_px - 2), kChipCornerRadius, kChipCornerRadius);
    painter.setPen(Qt::NoPen);
    painter.setBrush(ink);
    const double radius = size_px * kChipHoleRatio;
    painter.drawEllipse(QPointF(size_px * 0.5, size_px * 0.5), radius, radius);
    return QIcon(pixmap);
}

} // namespace Draw
