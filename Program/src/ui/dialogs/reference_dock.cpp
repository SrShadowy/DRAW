#include "reference_dock.hpp"

#include "../common/border_rect.hpp"
#include "../theme/theme.hpp"
#include <QApplication>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace Draw {

namespace {

constexpr int kHintFillAlpha = 50;
constexpr double kHintRadiusPx = 10;
constexpr int kKeepVisiblePx = 60;

// A sombra azul que mostra o encaixe antes de soltar.
class DockHint : public QWidget {
public:
    explicit DockHint(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }

protected:
    void paintEvent(QPaintEvent*) override {
        const QColor accent(Theme::Active().colors.brand.primary_action);
        QColor fill = accent;
        fill.setAlpha(kHintFillAlpha);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(accent);
        painter.setBrush(fill);
        painter.drawRoundedRect(BorderRect(rect()), kHintRadiusPx, kHintRadiusPx);
    }
};

bool IsRight(Qt::Corner corner) {
    return corner == Qt::TopRightCorner || corner == Qt::BottomRightCorner;
}

bool IsBottom(Qt::Corner corner) {
    return corner == Qt::BottomLeftCorner || corner == Qt::BottomRightCorner;
}

Qt::Corner CornerOf(bool right, bool bottom) {
    if (bottom) {
        return right ? Qt::BottomRightCorner : Qt::BottomLeftCorner;
    }
    return right ? Qt::TopRightCorner : Qt::TopLeftCorner;
}

Qt::CursorShape CursorFor(Qt::Edges edges) {
    const bool side = edges & (Qt::LeftEdge | Qt::RightEdge);
    const bool end = edges & (Qt::TopEdge | Qt::BottomEdge);
    if (side && end) {
        const bool falling = edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge);
        return falling ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    }
    if (side) {
        return Qt::SizeHorCursor;
    }
    return end ? Qt::SizeVerCursor : Qt::ArrowCursor;
}

} // namespace

QJsonObject ReferenceDock::Place::ToJson() const {
    return {{"corner", static_cast<int>(corner)}, {"gap_x", gap.x()}, {"gap_y", gap.y()},
            {"width", size.width()}, {"height", size.height()}, {"keep_open", keep_open}};
}

ReferenceDock::Place ReferenceDock::Place::FromJson(const QJsonObject& saved) {
    Place place;
    place.corner = static_cast<Qt::Corner>(std::clamp<int>(saved["corner"].toInt(place.corner), Qt::TopLeftCorner,
                                                           Qt::BottomRightCorner));
    place.gap = QPoint(saved["gap_x"].toInt(kCornerGapPx), saved["gap_y"].toInt(kCornerGapPx));
    place.size = QSize(saved["width"].toInt(kDefaultSize.width()), saved["height"].toInt(kDefaultSize.height()))
                     .expandedTo(kMinSize);
    place.keep_open = saved["keep_open"].toBool(true);
    return place;
}

ReferenceDock::ReferenceDock(QWidget& panel, QWidget& header, QWidget& body, QWidget& host, QWidget& canvas)
    : QObject(&panel), panel_(panel), header_(header), body_(body), host_(&host), canvas_(&canvas) {
    away_.setSingleShot(true);
    away_.setInterval(kCollapseDelayMs);
    connect(&away_, &QTimer::timeout, this, &ReferenceDock::CollapseIfAway);
}

void ReferenceDock::Attach() {
    if (attached_ || !host_ || !canvas_) {
        return;
    }
    const bool shown = panel_.isVisible();
    attached_ = true;
    // SubWindow: não é janela do sistema, mas também não mexe na janela inteira ao ser arrastado.
    panel_.setParent(host_, Qt::SubWindow);
    panel_.setMouseTracking(true);
    for (QObject* watched : {static_cast<QObject*>(&panel_), static_cast<QObject*>(&header_),
                             static_cast<QObject*>(host_), static_cast<QObject*>(canvas_)}) {
        watched->installEventFilter(this);
    }
    Reflow();
    panel_.setVisible(shown);
}

void ReferenceDock::Detach() {
    if (!attached_) {
        return;
    }
    const bool shown = panel_.isVisible();
    away_.stop();
    SetCollapsed(false);
    attached_ = false;
    for (QObject* watched : {static_cast<QObject*>(&panel_), static_cast<QObject*>(&header_),
                             static_cast<QObject*>(host_.data()), static_cast<QObject*>(canvas_.data())}) {
        if (watched) {
            watched->removeEventFilter(this);
        }
    }
    delete hint_;
    panel_.unsetCursor();
    panel_.setParent(host_, Qt::Window);
    panel_.resize(place_.size);
    panel_.setVisible(shown);
}

void ReferenceDock::SetPlace(const Place& place) {
    place_ = place;
    SetCollapsed(false);
    Reflow();
}

void ReferenceDock::SetKeepOpen(bool on) {
    if (place_.keep_open == on) {
        return;
    }
    place_.keep_open = on;
    if (on) {
        away_.stop();
        SetCollapsed(false);
    }
    emit placeChanged();
}

// O desenho, em coordenadas da janela. Com o canvas solto em outra janela, vale o miolo desta.
QRect ReferenceDock::Area() const {
    if (canvas_ && canvas_->window() == host_ && !canvas_->size().isEmpty()) {
        return QRect(canvas_->mapTo(host_.data(), QPoint(0, 0)), canvas_->size());
    }
    return host_->contentsRect();
}

QRect ReferenceDock::RectOf(const Place& place) const {
    const QRect area = Area();
    const QSize free = area.size() - QSize(2 * kCornerGapPx, 2 * kCornerGapPx);   // colunas largas deixam pouco desenho
    QSize size = place.size.boundedTo(free).expandedTo(QSize(kMinSize.width(), header_.sizeHint().height()));
    if (collapsed_) {
        const QMargins around = panel_.contentsMargins() + panel_.layout()->contentsMargins();
        size.setHeight(header_.sizeHint().height() + around.top() + around.bottom());
    }
    const int x = IsRight(place.corner) ? area.right() + 1 - place.gap.x() - size.width() : area.left() + place.gap.x();
    const int y = IsBottom(place.corner) ? area.bottom() + 1 - place.gap.y() - size.height() : area.top() + place.gap.y();
    // Numa janela menor ele ainda precisa sobrar o bastante para ser pego.
    QRect rect(QPoint(x, y), size);
    rect.moveLeft(std::clamp(x, kKeepVisiblePx - size.width(), std::max(0, host_->width() - kKeepVisiblePx)));
    rect.moveTop(std::clamp(y, 0, std::max(0, host_->height() - kKeepVisiblePx)));
    return rect;
}

ReferenceDock::Place ReferenceDock::PlaceAt(const QRect& rect) const {
    const QRect area = Area();
    Place place = place_;
    const bool right = rect.center().x() > area.center().x();
    const bool bottom = rect.center().y() > area.center().y();
    place.corner = CornerOf(right, bottom);
    place.gap = QPoint(right ? area.right() - rect.right() : rect.left() - area.left(),
                       bottom ? area.bottom() - rect.bottom() : rect.top() - area.top());
    return place;
}

QRect ReferenceDock::Snapped(QRect rect) const {
    const QRect inner = Area().adjusted(kCornerGapPx, kCornerGapPx, -kCornerGapPx, -kCornerGapPx);
    if (std::abs(rect.left() - inner.left()) < kSnapReachPx || rect.left() < inner.left()) {
        rect.moveLeft(inner.left());
    } else if (std::abs(rect.right() - inner.right()) < kSnapReachPx || rect.right() > inner.right()) {
        rect.moveRight(inner.right());
    }
    if (std::abs(rect.top() - inner.top()) < kSnapReachPx || rect.top() < inner.top()) {
        rect.moveTop(inner.top());
    } else if (std::abs(rect.bottom() - inner.bottom()) < kSnapReachPx || rect.bottom() > inner.bottom()) {
        rect.moveBottom(inner.bottom());
    }
    return rect;
}

void ReferenceDock::Reflow() {
    if (!attached_ || !host_ || gesture_ != Gesture::None) {
        return;
    }
    panel_.setGeometry(RectOf(place_));
    panel_.raise();   // trocar de interface põe outro miolo na janela, por cima
}

void ReferenceDock::SetCollapsed(bool on) {
    if (collapsed_ == on) {
        return;
    }
    collapsed_ = on;
    body_.setVisible(!on);
    Reflow();
}

void ReferenceDock::CollapseIfAway() {
    if (!attached_ || place_.keep_open || gesture_ != Gesture::None) {
        return;
    }
    const bool in_use = panel_.underMouse() || QApplication::mouseButtons() != Qt::NoButton ||
                        QApplication::activePopupWidget() || QApplication::activeModalWidget();
    if (in_use) {
        away_.start();
        return;
    }
    SetCollapsed(true);
}

Qt::Edges ReferenceDock::EdgesAt(const QPoint& pos) const {
    if (collapsed_) {
        return {};
    }
    Qt::Edges edges;
    edges.setFlag(Qt::LeftEdge, pos.x() < kEdgePx);
    edges.setFlag(Qt::RightEdge, pos.x() >= panel_.width() - kEdgePx);
    edges.setFlag(Qt::TopEdge, pos.y() < kEdgePx);
    edges.setFlag(Qt::BottomEdge, pos.y() >= panel_.height() - kEdgePx);
    return edges;
}

bool ReferenceDock::eventFilter(QObject* watched, QEvent* event) {
    if (watched == host_ || watched == canvas_) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Move || event->type() == QEvent::ParentChange) {
            QTimer::singleShot(0, this, &ReferenceDock::Reflow);   // depois de o layout assentar
        }
        return false;
    }
    if (watched == &panel_ && event->type() == QEvent::Enter) {
        away_.stop();
        SetCollapsed(false);
    } else if (watched == &panel_ && event->type() == QEvent::Leave && !place_.keep_open) {
        away_.start();
    } else if (watched == &panel_ && event->type() == QEvent::Show) {
        Reflow();
    }
    return HandleMouse(watched, event);
}

bool ReferenceDock::HandleMouse(QObject* watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::MouseButtonPress:
        return Press(watched, *static_cast<QMouseEvent*>(event));
    case QEvent::MouseMove: {
        const auto& mouse = *static_cast<QMouseEvent*>(event);
        if (gesture_ != Gesture::None) {
            Drag(mouse.globalPosition());
            return true;
        }
        if (watched == &panel_) {
            panel_.setCursor(CursorFor(EdgesAt(mouse.position().toPoint())));
        }
        return false;
    }
    case QEvent::MouseButtonRelease:
        if (gesture_ == Gesture::None) {
            return false;
        }
        Drop();
        return true;
    default:
        return false;
    }
}

bool ReferenceDock::Press(QObject* watched, const QMouseEvent& mouse) {
    if (mouse.button() != Qt::LeftButton) {
        return false;
    }
    edges_ = watched == &panel_ ? EdgesAt(mouse.position().toPoint()) : Qt::Edges{};
    if (watched == &panel_ && !edges_) {
        return false;
    }
    gesture_ = edges_ ? Gesture::Stretch : Gesture::Move;
    grabbed_ = mouse.globalPosition();
    start_ = panel_.geometry();
    return true;
}

void ReferenceDock::Drag(const QPointF& global) {
    const QPoint by = (global - grabbed_).toPoint();
    if (gesture_ == Gesture::Move) {
        const QRect rect = start_.translated(by);
        panel_.move(rect.topLeft());
        ShowHint(Snapped(rect));
        return;
    }
    QRect rect = start_;
    if (edges_ & Qt::LeftEdge) {
        rect.setLeft(std::min(rect.left() + by.x(), rect.right() + 1 - kMinSize.width()));
    } else if (edges_ & Qt::RightEdge) {
        rect.setWidth(std::max(rect.width() + by.x(), kMinSize.width()));
    }
    if (edges_ & Qt::TopEdge) {
        rect.setTop(std::min(rect.top() + by.y(), rect.bottom() + 1 - kMinSize.height()));
    } else if (edges_ & Qt::BottomEdge) {
        rect.setHeight(std::max(rect.height() + by.y(), kMinSize.height()));
    }
    panel_.setGeometry(rect);
}

void ReferenceDock::Drop() {
    const Gesture done = std::exchange(gesture_, Gesture::None);
    delete hint_;
    if (panel_.geometry() == start_) {   // só um clique
        return;
    }
    if (done == Gesture::Stretch) {
        place_.size = panel_.size();
        place_ = PlaceAt(panel_.geometry());
    } else {
        place_ = PlaceAt(Snapped(panel_.geometry()));
    }
    Reflow();
    emit placeChanged();
}

void ReferenceDock::ShowHint(const QRect& rect) {
    if (rect == panel_.geometry()) {
        delete hint_;
        return;
    }
    if (!hint_) {
        hint_ = new DockHint(host_);
    }
    hint_->setGeometry(rect);
    hint_->show();
    panel_.raise();
}

void PaintDockFrame(QWidget& panel) {
    const ThemePalette& colors = Theme::Active().colors;
    QPainter painter(&panel);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(colors.surface.window));
    painter.setPen(QColor(colors.border.standard));
    painter.drawRoundedRect(BorderRect(panel.rect()), kHintRadiusPx, kHintRadiusPx);
}

} // namespace Draw
