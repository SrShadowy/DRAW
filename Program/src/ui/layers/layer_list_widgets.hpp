#pragma once

#include <QWidget>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPolygonF>
#include <QDrag>
#include <QMimeData>
#include <QApplication>
#include <QPoint>
#include <QPushButton>
#include <functional>
#include <memory>
#include "layer_drop_target.hpp"
#include "../common/ui_icons.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

class LayerRowWidget : public QWidget {
public:
    int layer_idx = 0;
    std::function<void(int, Qt::KeyboardModifiers)> click_fn;
    std::function<void(int)> dbl_fn;
    std::function<bool()> has_multi_selection_fn;
    bool clean = false;   // visual das interfaces por zonas: linha sem moldura
    QPushButton* pen_btn = nullptr;
    QLabel* thumb_label = nullptr;
    QPushButton* mask_btn = nullptr;   // F25: só em camada com máscara

    explicit LayerRowWidget(QWidget* p = nullptr) : QWidget(p) {
        setAttribute(Qt::WA_Hover, true);
    }

    void SetSelectionVisual(bool is_active, bool is_selected, bool is_folder) {
        is_selected_ = is_selected || is_active;
        setStyleSheet(clean ? ThemeProject::LayerPanelTheme::CleanRowStyle(is_active, is_selected)
                            : ThemeProject::LayerPanelTheme::RowStyle(is_active, is_selected, is_folder));
        if (pen_btn) {
            pen_btn->setIcon(is_active ? UiIcons::PenNib(14) : QIcon());
            pen_btn->setToolTip(is_active ? UiText::tr("Camada Ativa para Edição") : UiText::tr("Clique para Ativar Camada"));
        }
    }

    void SetActiveVisual(bool is_active, bool is_folder) {
        SetSelectionVisual(is_active, is_active, is_folder);
    }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton) {
            drag_start_pos_ = e->pos();
            is_drag_candidate_ = true;
            const Qt::KeyboardModifiers mods = e->modifiers();
            const bool has_mod = (mods & (Qt::ControlModifier | Qt::ShiftModifier)) != 0;
            if (!has_mod && is_selected_ && has_multi_selection_fn && has_multi_selection_fn()) {
                pending_click_on_release_ = true;
                pending_modifiers_ = mods;
            } else {
                pending_click_on_release_ = false;
                if (click_fn) {
                    click_fn(layer_idx, mods);
                }
            }
            e->accept();
            return;
        }
        QWidget::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent* e) override {
        if (is_drag_candidate_ && (e->buttons() & Qt::LeftButton)) {
            int dist = (e->pos() - drag_start_pos_).manhattanLength();
            if (dist >= QApplication::startDragDistance()) {
                is_drag_candidate_ = false;
                pending_click_on_release_ = false;
                auto* drag = new QDrag(this);
                auto* mime = new QMimeData();
                mime->setData("application/x-draw-layer", QByteArray::number(layer_idx));
                drag->setMimeData(mime);

                QPixmap pix = grab();
                drag->setPixmap(pix);
                drag->setHotSpot(QPoint(pix.width() / 4, pix.height() / 2));
                drag->exec(Qt::MoveAction);
                return;
            }
        }
        QWidget::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && pending_click_on_release_) {
            pending_click_on_release_ = false;
            if (click_fn) {
                click_fn(layer_idx, pending_modifiers_);
            }
        }
        is_drag_candidate_ = false;
        QWidget::mouseReleaseEvent(e);
    }

    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && dbl_fn) {
            dbl_fn(layer_idx);
        }
        QWidget::mouseDoubleClickEvent(e);
    }

    void dragEnterEvent(QDragEnterEvent* e) override {
        e->ignore();
    }

    void dragMoveEvent(QDragMoveEvent* e) override {
        e->ignore();
    }

    void dropEvent(QDropEvent* e) override {
        e->ignore();
    }

private:
    QPoint drag_start_pos_;
    bool is_drag_candidate_ = false;
    bool is_selected_ = false;
    bool pending_click_on_release_ = false;
    Qt::KeyboardModifiers pending_modifiers_ = Qt::NoModifier;
};

class LayerListWidget : public QListWidget {
public:
    std::function<void(int, const LayerDrop&)> reorder_fn;

    explicit LayerListWidget(QWidget* p = nullptr) : QListWidget(p) {
        setAcceptDrops(true);
        viewport()->setAcceptDrops(true);
        setDropIndicatorShown(false);
        setDragDropMode(QAbstractItemView::DropOnly);
    }

    void SetCanvas(std::shared_ptr<Canvas> canvas) noexcept {
        canvas_ = canvas;
    }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasFormat("application/x-draw-layer")) {
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (event->mimeData()->hasFormat("application/x-draw-layer") && canvas_) {
            mark_ = MarkAt(event->position().toPoint());
            viewport()->update();
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        mark_ = {};
        viewport()->update();
        QListWidget::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent* event) override {
        mark_ = {};
        viewport()->update();
        if (!event->mimeData()->hasFormat("application/x-draw-layer") || !canvas_) {
            event->ignore();
            return;
        }
        const int from_layer_idx = event->mimeData()->data("application/x-draw-layer").toInt();
        if (reorder_fn) {
            reorder_fn(from_layer_idx, MarkAt(event->position().toPoint()).drop);
        }
        event->acceptProposedAction();
    }

    void paintEvent(QPaintEvent* event) override {
        QListWidget::paintEvent(event);

        if (mark_.line_y < 0) {
            return;
        }
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor mark_color(239, 68, 68);
        const int w = viewport()->width();
        const int y = mark_.line_y;
        p.setPen(QPen(mark_color, 2.0f));
        if (!mark_.folder_row.isNull()) {   // entra na pasta: a linha dela inteira
            p.drawRect(mark_.folder_row.adjusted(1, 1, -1, -1));
            return;
        }
        const int x = mark_.indent_px;   // o recuo diz em que pasta cai
        p.drawLine(x + 6, y, w - 6, y);

        p.setBrush(mark_color);
        p.setPen(Qt::NoPen);
        QPolygonF left_tri;
        left_tri << QPointF(x + 2.0f, y - 4.0f) << QPointF(x + 7.0f, y) << QPointF(x + 2.0f, y + 4.0f);
        p.drawPolygon(left_tri);
        QPolygonF right_tri;
        right_tri << QPointF(w - 2.0f, y - 4.0f) << QPointF(w - 7.0f, y) << QPointF(w - 2.0f, y + 4.0f);
        p.drawPolygon(right_tri);
    }

private:
    struct DropMark {
        LayerDrop drop;
        int line_y = -1;       // -1 = sem marca
        int indent_px = 0;
        QRect folder_row;      // só quando entra na pasta dessa linha
    };

    // Onde cairia uma camada solta em `pos`, e como mostrar. O arrastar e o soltar usam a mesma conta.
    [[nodiscard]] DropMark MarkAt(const QPoint& pos) const {
        DropMark mark;
        const QListWidgetItem* target = itemAt(pos);
        if (!target) {
            mark.drop = DropUnderEverything();
            mark.line_y = count() > 0 ? visualItemRect(item(count() - 1)).bottom() : -1;
            return mark;
        }
        const QRect rect = visualItemRect(target);
        const QListWidgetItem* next = item(row(target) + 1);
        const double part = static_cast<double>(pos.y() - rect.top()) / rect.height();
        mark.drop = ResolveLayerDrop(*canvas_, target->data(Qt::UserRole).toInt(),
                                     next ? next->data(Qt::UserRole).toInt() : -1, part);
        mark.line_y = mark.drop.below ? rect.bottom() : rect.top();
        mark.indent_px = DropIndentPx(*canvas_, mark.drop.parent_id);
        if (DropsIntoFolder(*canvas_, mark.drop)) {
            mark.folder_row = rect;
        }
        return mark;
    }

    DropMark mark_;
    std::shared_ptr<Canvas> canvas_;
};

} // namespace Draw
