#include "floating_canvas_host.hpp"
#include "canvas_widget.hpp"
#include "canvas_snapshot_view.hpp"
#include "../common/ui_icons.hpp"
#include "../main_window/startmain.h"
#include "../common/ui_text.hpp"
#include <QCoreApplication>
#include <QApplication>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QContextMenuEvent>
#include <QTabBar>
#include <QToolButton>
#include <QWindow>
#include <cmath>

namespace Draw {

namespace {

class TabTearOffFilter : public QObject {
public:
    TabTearOffFilter(QTabBar* tabs, StartMain* owner) : QObject(tabs), tabs_(tabs), owner_(owner) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched != tabs_ || !owner_) {
            return QObject::eventFilter(watched, event);
        }
        switch (event->type()) {
            case QEvent::MouseButtonPress: {
                auto* mouse = static_cast<QMouseEvent*>(event);
                pressed_index_ = tabs_->tabAt(mouse->position().toPoint());
                tracking_ = mouse->button() == Qt::LeftButton && pressed_index_ >= 0;
                break;
            }
            case QEvent::MouseMove: {
                if (tracking_) {
                    auto* mouse = static_cast<QMouseEvent*>(event);
                    const int dy = static_cast<int>(
                        std::abs(mouse->position().y() - tabs_->rect().center().y()));
                    if (dy > (tabs_->height() / 2) + FloatingCanvasHost::kTabTearOffMarginPx) {
                        tracking_ = false;
                        // F11b: destaca a aba ARRASTADA, nao todas.
                        owner_->FloatDocument(pressed_index_);
                    }
                }
                break;
            }
            case QEvent::ContextMenu: {
                auto* ctx = static_cast<QContextMenuEvent*>(event);
                const int index = tabs_->tabAt(ctx->pos());
                if (index < 0) {
                    break;
                }
                QMenu menu(tabs_);
                QAction* act_float = menu.addAction(QCoreApplication::translate("FloatingCanvasHost", "Destacar em janela"));
                if (menu.exec(ctx->globalPos()) == act_float) {
                    owner_->FloatDocument(index);
                }
                return true;
            }
            case QEvent::MouseButtonRelease:
                tracking_ = false;
                break;
            default:
                break;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QTabBar* tabs_ = nullptr;
    StartMain* owner_ = nullptr;
    bool tracking_ = false;
    int pressed_index_ = -1;
};

} // namespace

FloatingCanvasHost::FloatingCanvasHost(StartMain* owner, QWidget* parent)
    : QWidget(parent, Qt::Window  | Qt::FramelessWindowHint), owner_(owner) {
    setObjectName("FloatingCanvasHost");
    setWindowTitle(UiText::tr("Canvas flutuante — DRAW"));
    // Sem WA_DeleteOnClose: o host sobrevive a fechar/abrir para nao perder o canvas.
    setAttribute(Qt::WA_DeleteOnClose, false);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);


    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(5);

    BuildHeader();
    layout->addWidget(header_);


    body_ = new QWidget(this);
    auto* body_layout = new QVBoxLayout(body_);
    body_layout->setContentsMargins(0, 0, 0, 0);
    body_layout->setSpacing(0);
    layout->addWidget(body_, 1);

    snapshot_ = new CanvasSnapshotView(body_);
    snapshot_->hide();
    body_layout->addWidget(snapshot_, 1);
    connect(snapshot_, &CanvasSnapshotView::clicked, this, [this]() {
        activateWindow();
        emit activated();
    });

    resize(owner ? owner->width() - kDefaultWidthGap : 800,
           owner ? owner->height() - kDefaultHeightGap : 600);
}

Qt::Edges FloatingCanvasHost::HitTestResizeEdges(const QPoint& pos) const {
    constexpr int border = 5;

    Qt::Edges edges{};

    if (pos.x() <= border) {
        edges |= Qt::LeftEdge;
    } else if (pos.x() >= width() - border) {
        edges |= Qt::RightEdge;
    }

    if (pos.y() <= border) {
        edges |= Qt::TopEdge;
    } else if (pos.y() >= height() - border) {
        edges |= Qt::BottomEdge;
    }

    return edges;
}


void FloatingCanvasHost::BuildHeader() {
    header_ = new QWidget(this);
    header_->setObjectName("FloatingCanvasHeader");
    header_->setFixedHeight(kHeaderHeight);
    header_->installEventFilter(this);
    header_->setCursor(Qt::SizeAllCursor);

    auto* row = new QHBoxLayout(header_);
    row->setContentsMargins(8, 0, 4, 0);
    row->setSpacing(6);

    title_label_ = new QLabel(UiText::tr("Canvas flutuante"), header_);
    row->addWidget(title_label_);
    row->addStretch(1);

    auto* btn_dock = MakeTitleButton(UiIcons::Detach(),
                                     UiText::tr("Reencaixar na janela principal (duplo clique na barra)"), header_);
    btn_dock->setObjectName("FloatingCanvasDockButton");
    connect(btn_dock, &QToolButton::clicked, this, &FloatingCanvasHost::dockRequested);

    auto* btn_close = MakeTitleButton(UiIcons::Close(), UiText::tr("Fechar documento (Ctrl+W)"), header_);
    btn_close->setObjectName("FloatingCanvasCloseButton");
    connect(btn_close, &QToolButton::clicked, this, &FloatingCanvasHost::closeRequested);

    row->addWidget(btn_dock);
    row->addWidget(btn_close);
}

QToolButton* FloatingCanvasHost::MakeTitleButton(const QIcon& icon, const QString& tooltip,
                                                 QWidget* parent) {
    auto* button = new QToolButton(parent);
    button->setAutoRaise(true);
    button->setCursor(Qt::ArrowCursor);
    button->setFocusPolicy(Qt::NoFocus);   // clicar nao rouba o foco do canvas
    button->setToolTip(tooltip);
    button->setIcon(icon);
    const int side = parent->style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, button);
    button->setIconSize(QSize(side, side));
    return button;
}

void FloatingCanvasHost::AttachCanvas(CanvasWidget* canvas) {
    if (!canvas || canvas == attached_canvas_) {
        return;
    }
    attached_canvas_ = canvas;
    snapshot_->hide();
    snapshot_->ClearSnapshot();
    canvas->setParent(body_);
    if (body_->layout()) {
        body_->layout()->addWidget(canvas);
    }
    canvas->show();
    canvas->setFocus(Qt::OtherFocusReason);
}

void FloatingCanvasHost::DetachCanvas() {
    // O chamador ja reparentou o canvas; aqui so solta a referencia para nao destrui-lo junto.
    attached_canvas_ = nullptr;
}

void FloatingCanvasHost::ShowSnapshot(const QPixmap& snapshot) {
    attached_canvas_ = nullptr;
    snapshot_->SetSnapshot(snapshot);
    snapshot_->SetHint(snapshot.isNull() ? UiText::tr("Clique para editar este documento") : QString());
    snapshot_->show();
}

void FloatingCanvasHost::SetDocumentTitle(const QString& title) {
    setWindowTitle(title + " — DRAW");
    if (title_label_) {
        title_label_->setText(title);
    }
}

StartMain* FloatingCanvasHost::OwnerOf(const QWidget* widget) {
    if (!widget) {
        return nullptr;
    }
    QWidget* top = widget->window();
    if (auto* host = qobject_cast<FloatingCanvasHost*>(top)) {
        return host->Owner();
    }
    return qobject_cast<StartMain*>(top);
}

bool FloatingCanvasHost::IsOwnedWindowActive(const StartMain* owner) {
    if (!owner) {
        return false;
    }
    QWidget* active = QApplication::activeWindow();
    if (active == owner) {
        return true;
    }
    const auto hosts = owner->findChildren<FloatingCanvasHost*>();
    for (const auto* host : hosts) {
        if (host->isVisible() && active == host) {
            return true;
        }
    }
    // Plataformas sem activeWindow() confiavel (offscreen/headless): mesmo criterio de antes.
    return active == nullptr && owner->isActiveWindow();
}

void FloatingCanvasHost::InstallTabTearOff(QTabBar* tabs, StartMain* owner) {
    if (!tabs || !owner) {
        return;
    }
    tabs->installEventFilter(new TabTearOffFilter(tabs, owner));
}

void FloatingCanvasHost::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        emit activated();
    }
}

void FloatingCanvasHost::closeEvent(QCloseEvent* event) {
    // Fechar a janela flutuante NAO pode levar o canvas junto: reencaixa.
    event->ignore();
    emit dockRequested();
}

bool FloatingCanvasHost::eventFilter(QObject* watched, QEvent* event) {
    if (watched == header_) {
        switch (event->type()) {
            case QEvent::MouseButtonPress: {
                auto* mouse = static_cast<QMouseEvent*>(event);
                if (mouse->button() == Qt::LeftButton) {
                    if (QWindow* win = windowHandle(); win && win->startSystemMove()) {
                        event->accept();
                        return true;
                    }
                    dragging_ = true;
                    drag_offset_ = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                    event->accept();
                    return true;
                }
                break;
            }
            case QEvent::MouseMove: {
                if (dragging_) {
                    auto* mouse = static_cast<QMouseEvent*>(event);
                    move(mouse->globalPosition().toPoint() - drag_offset_);
                    event->accept();
                    return true;
                }
                break;
            }
            case QEvent::MouseButtonRelease: {
                if (dragging_) {
                    dragging_ = false;
                    event->accept();
                    return true;
                }
                break;
            }
            case QEvent::MouseButtonDblClick: {
                emit dockRequested();
                event->accept();
                return true;
            }
            default:
                break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FloatingCanvasHost::moveEvent(QMoveEvent* event) {
    QWidget::moveEvent(event);
    if (owner_ && isVisible()) {
        owner_->last_floating_geometry_ = geometry();
    }
    if (owner_ && !owner_->is_restoring_layout_) {
        owner_->layout_store_.ScheduleSave();
    }
}

void FloatingCanvasHost::mouseMoveEvent(QMouseEvent* event) {
    const Qt::Edges edges = HitTestResizeEdges(event->position().toPoint());
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeFDiagCursor);
    } else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeBDiagCursor);
    } else if (edges & (Qt::LeftEdge | Qt::RightEdge)) {
        setCursor(Qt::SizeHorCursor);
    } else if (edges & (Qt::TopEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeVerCursor);
    } else {
        unsetCursor();
    }
    QWidget::mouseMoveEvent(event);
}

void FloatingCanvasHost::leaveEvent(QEvent* event) {
    unsetCursor();
    QWidget::leaveEvent(event);
}

void FloatingCanvasHost::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const Qt::Edges edge = HitTestResizeEdges(event->position().toPoint());
        if (edge == Qt::Edges{}) {
            return;
        }
        if (QWindow* win = windowHandle(); win && win->startSystemResize(edge)) {
            event->accept();
        }
    }
}


void FloatingCanvasHost::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (owner_ && isVisible()) {
        owner_->last_floating_geometry_ = geometry();
    }
    if (owner_ && !owner_->is_restoring_layout_) {
        owner_->layout_store_.ScheduleSave();
    }
}



} // namespace Draw
