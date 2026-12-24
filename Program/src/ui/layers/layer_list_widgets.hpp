#pragma once

#include <QWidget>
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
    QPushButton* pen_btn = nullptr;
    QLabel* thumb_label = nullptr;
    QPushButton* mask_btn = nullptr;   // F25: só em camada com máscara

    explicit LayerRowWidget(QWidget* p = nullptr) : QWidget(p) {
        setAttribute(Qt::WA_Hover, true);
    }

    void SetSelectionVisual(bool is_active, bool is_selected, bool is_folder) {
        is_selected_ = is_selected || is_active;
        setStyleSheet(ThemeProject::LayerPanelTheme::RowStyle(is_active, is_selected, is_folder));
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
    std::function<void(int, int, bool)> reorder_fn;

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
        if (event->mimeData()->hasFormat("application/x-draw-layer")) {
            QPoint pos = event->position().toPoint();
            QListWidgetItem* target_item = itemAt(pos);
            if (target_item) {
                QRect rect = visualItemRect(target_item);
                int to_layer_idx = target_item->data(Qt::UserRole).toInt();
                const Layer* tl = canvas_ ? canvas_->GetLayer(to_layer_idx) : nullptr;
                bool is_folder = (tl && tl->Type() == LayerType::Folder);
                int threshold_y = is_folder ? (rect.top() + 4) : (rect.top() + rect.height() / 2);
                drop_line_y_ = (pos.y() >= threshold_y) ? rect.bottom() : rect.top();
            } else if (count() > 0) {
                QRect last_rect = visualItemRect(item(count() - 1));
                drop_line_y_ = last_rect.bottom();
            } else {
                drop_line_y_ = -1;
            }
            viewport()->update();
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        drop_line_y_ = -1;
        viewport()->update();
        QListWidget::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent* event) override {
        drop_line_y_ = -1;
        viewport()->update();

        if (event->mimeData()->hasFormat("application/x-draw-layer")) {
            int from_layer_idx = event->mimeData()->data("application/x-draw-layer").toInt();
            QPoint pos = event->position().toPoint();
            QListWidgetItem* target_item = itemAt(pos);
            bool drop_below = false;
            if (!target_item && count() > 0) {
                target_item = item(count() - 1);
                drop_below = true;
            }
            if (target_item) {
                int to_layer_idx = target_item->data(Qt::UserRole).toInt();
                QRect rect = visualItemRect(target_item);
                const Layer* tl = canvas_ ? canvas_->GetLayer(to_layer_idx) : nullptr;
                bool is_folder = (tl && tl->Type() == LayerType::Folder);
                int threshold_y = is_folder ? (rect.top() + 4) : (rect.top() + rect.height() / 2);
                if (pos.y() >= 0) {
                    drop_below = (pos.y() >= threshold_y);
                }
                if (reorder_fn) {
                    reorder_fn(from_layer_idx, to_layer_idx, drop_below);
                }
            }
            event->acceptProposedAction();
            return;
        }
        event->ignore();
    }

    void paintEvent(QPaintEvent* event) override {
        QListWidget::paintEvent(event);

        if (drop_line_y_ >= 0) {
            QPainter p(viewport());
            p.setRenderHint(QPainter::Antialiasing, true);

            int w = viewport()->width();
            p.setPen(QPen(QColor(239, 68, 68), 2.0f));
            p.drawLine(6, drop_line_y_, w - 6, drop_line_y_);

            p.setBrush(QColor(239, 68, 68));
            p.setPen(Qt::NoPen);

            QPolygonF left_tri;
            left_tri << QPointF(2.0f, drop_line_y_ - 4.0f)
                     << QPointF(7.0f, static_cast<qreal>(drop_line_y_))
                     << QPointF(2.0f, drop_line_y_ + 4.0f);
            p.drawPolygon(left_tri);

            QPolygonF right_tri;
            right_tri << QPointF(w - 2.0f, drop_line_y_ - 4.0f)
                      << QPointF(w - 7.0f, static_cast<qreal>(drop_line_y_))
                      << QPointF(w - 2.0f, drop_line_y_ + 4.0f);
            p.drawPolygon(right_tri);
        }
    }

private:
    int drop_line_y_ = -1;
    std::shared_ptr<Canvas> canvas_;
};

} // namespace Draw
