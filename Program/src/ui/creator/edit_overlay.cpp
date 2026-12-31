#include "edit_overlay.hpp"

#include "../common/ui_text.hpp"
#include "creator_look.hpp"
#include "../interface/piece_icons.hpp"
#include "../interface/drop_map.hpp"
#include "../interface/live_shell.hpp"
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

const QColor kMark(Look::kAccent);
const QColor kSoftMark(Look::kSoftInk);
constexpr int kLinePx = 2;
constexpr int kTagPaddingPx = 6;
constexpr int kInsertPx = 4;
constexpr int kSlotFillAlpha = 60;
constexpr int kHoverFillAlpha = 150;
constexpr int kChipHeightPx = 34;
constexpr double kRoundPx = 8;

QColor Faded(int alpha) {
    QColor color = kMark;
    color.setAlpha(alpha);
    return color;
}

} // namespace

bool DragPiece(QWidget* source, const QString& id) {
    const PieceInfo* info = FindPiece(id);
    auto* data = new QMimeData();
    data->setData(kPieceMime, id.toUtf8());
    QDrag drag(source);
    drag.setMimeData(data);
    const QString text = info ? UiText::tr(info->name) : id;
    const QFontMetrics metrics(source->font());
    const double ratio = source->devicePixelRatioF();
    const QSize size(metrics.horizontalAdvance(text) + kPieceIconPx + 34, kChipHeightPx);
    QPixmap label(size * ratio);
    label.setDevicePixelRatio(ratio);
    label.fill(Qt::transparent);
    QPainter painter(&label);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kMark);
    painter.drawRoundedRect(QRectF(QPointF(), size), kRoundPx, kRoundPx);
    PieceIcon(id, Qt::white).paint(&painter, QRect(10, (size.height() - kPieceIconPx) / 2, kPieceIconPx, kPieceIconPx));
    painter.setPen(Qt::white);
    painter.setFont(source->font());
    painter.drawText(QRect(kPieceIconPx + 18, 0, size.width(), size.height()), Qt::AlignVCenter, text);
    painter.end();
    drag.setPixmap(label);
    drag.setHotSpot(QPoint(-8, -8));
    return drag.exec(Qt::MoveAction) != Qt::IgnoreAction;
}

EditOverlay::EditOverlay(Model& model, QWidget& draw, LiveShell& shell, QWidget* parent)
    : QWidget(parent), model_(model), draw_(draw), shell_(shell) {
    setObjectName(QStringLiteral("editOverlay"));
    setAcceptDrops(true);
    setMouseTracking(true);
    connect(&shell, &LiveShell::laidOut, this, [this]() {
        PlaceSlots();
        update();
    });
    connect(&model, &Model::selectionChanged, this, qOverload<>(&QWidget::update));
}

void EditOverlay::SetPicture(const QPixmap& picture) {
    picture_ = picture;
    scaled_ = QPixmap();
    update();
}

void EditOverlay::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    scaled_ = QPixmap();
}

double EditOverlay::Scale() const {
    return draw_.width() > 0 ? static_cast<double>(width()) / draw_.width() : 1.0;
}

QRect EditOverlay::ToView(const QRect& in_shell) const {
    const QRect in_draw = in_shell.translated(shell_.mapTo(&draw_, QPoint(0, 0)));
    const double scale = Scale();
    return QRectF(in_draw.x() * scale, in_draw.y() * scale, in_draw.width() * scale, in_draw.height() * scale).toRect();
}

QPoint EditOverlay::ToShell(const QPoint& in_view) const {
    return (QPointF(in_view) / Scale()).toPoint() - shell_.mapTo(&draw_, QPoint(0, 0));
}

void EditOverlay::PlaceSlots() {
    slots_ = VacantSlots(shell_);
}

QRect EditOverlay::AreaOf(ZoneId id) const {
    return shell_.Spec().At(id).on ? shell_.ZoneRect(id) : (dragging_ ? SlotRect(id) : QRect());
}

EditOverlay::Target EditOverlay::TargetAt(const QPoint& in_view) const {
    const QPoint pos = ToShell(in_view);
    // As soltas estão por cima: elas respondem primeiro.
    std::vector<ZoneId> order(kAllZones.begin(), kAllZones.end());
    std::stable_partition(order.begin(), order.end(), [this](ZoneId id) {
        return shell_.Spec().At(id).on && shell_.Spec().At(id).mode != ZoneMode::Fixed;
    });
    for (const ZoneId id : order) {
        if (!AreaOf(id).contains(pos)) {
            continue;
        }
        Target target{true, id, static_cast<int>(shell_.Spec().At(id).pieces.size())};
        for (int i = 0; i < shell_.Spec().At(id).pieces.size(); ++i) {
            const QRect piece = shell_.PieceRect(id, i);
            const bool before = IsHorizontal(id) ? pos.x() < piece.center().x() : pos.y() < piece.center().y();
            if (!piece.isEmpty() && before) {
                target.at = i;
                break;
            }
        }
        return target;
    }
    return {};
}

QString EditOverlay::PieceAt(const QPoint& pos) const {
    const Target target = TargetAt(pos);
    if (!target.valid) {
        return {};
    }
    const QStringList& pieces = shell_.Spec().At(target.zone).pieces;
    for (int i = 0; i < pieces.size(); ++i) {
        if (shell_.PieceRect(target.zone, i).contains(ToShell(pos))) {
            return pieces[i];
        }
    }
    return {};
}

void EditOverlay::SetDragging(bool on) {
    dragging_ = on;
    if (!on) {
        target_ = {};
    }
    update();
}

void EditOverlay::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    const double ratio = devicePixelRatioF();
    if (scaled_.isNull() && !picture_.isNull()) {
        scaled_ = picture_.scaled(size() * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        scaled_.setDevicePixelRatio(ratio);
    }
    painter.drawPixmap(0, 0, scaled_);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const ZoneId id : kAllZones) {
        const ZoneSpec& zone = shell_.Spec().At(id);
        const QRect area = ToView(AreaOf(id)).adjusted(1, 1, -1, -1);
        if (AreaOf(id).isEmpty() || (!zone.on && !dragging_)) {
            continue;
        }
        const bool aimed = dragging_ && target_.valid && target_.zone == id;
        const bool hides = zone.on && (zone.mode == ZoneMode::Edge || zone.mode == ZoneMode::Drawer);
        if (aimed || !zone.on) {
            painter.fillRect(area, Faded(aimed ? kHoverFillAlpha : kSlotFillAlpha));
        }
        if (aimed || !zone.on || hides) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(hides && !aimed ? kSoftMark : kMark, aimed ? kLinePx : 1, aimed ? Qt::SolidLine : Qt::DashLine));
            painter.drawRect(area);
        }
        if (!zone.on) {
            PaintTag(painter, area.center(), ZoneName(id));
        }
    }
    if (dragging_) {
        PaintInsertion(painter);
    } else {
        PaintSelection(painter);
    }
}

void EditOverlay::PaintTag(QPainter& painter, const QPoint& center, const QString& text) const {
    QRect tag(0, 0, painter.fontMetrics().horizontalAdvance(text) + 2 * kTagPaddingPx,
              painter.fontMetrics().height() + kTagPaddingPx);
    tag.moveCenter(center);
    tag.moveLeft(std::clamp(tag.left(), 0, std::max(0, width() - tag.width())));
    tag.moveTop(std::clamp(tag.top(), 0, std::max(0, height() - tag.height())));
    painter.setPen(Qt::NoPen);
    painter.setBrush(kMark);
    painter.drawRoundedRect(tag, kRoundPx / 2, kRoundPx / 2);
    painter.setPen(Qt::white);
    painter.drawText(tag, Qt::AlignCenter, text);
}

void EditOverlay::PaintInsertion(QPainter& painter) const {
    if (!target_.valid || !shell_.Spec().At(target_.zone).on) {
        return;
    }
    const QStringList& pieces = shell_.Spec().At(target_.zone).pieces;
    const bool bar = IsHorizontal(target_.zone);
    const QRect zone = ToView(shell_.ZoneRect(target_.zone));
    int edge = bar ? zone.left() + kInsertPx : zone.top() + kInsertPx;
    if (target_.at < pieces.size()) {
        const QRect next = ToView(shell_.PieceRect(target_.zone, target_.at));
        edge = bar ? next.left() : next.top();
    } else {
        for (int i = 0; i < pieces.size(); ++i) {
            const QRect piece = shell_.PieceRect(target_.zone, i);
            edge = piece.isEmpty() ? edge : std::max(edge, bar ? ToView(piece).right() : ToView(piece).bottom());
        }
    }
    painter.fillRect(bar ? QRect(edge - kInsertPx / 2, zone.top(), kInsertPx, zone.height())
                         : QRect(zone.left(), edge - kInsertPx / 2, zone.width(), kInsertPx), kSoftMark);
}

void EditOverlay::PaintSelection(QPainter& painter) const {
    const ZoneId zone = model_.Zone();
    if (!shell_.Spec().At(zone).on) {
        return;
    }
    const int index = static_cast<int>(shell_.Spec().At(zone).pieces.indexOf(model_.Piece()));
    const PieceInfo* info = index >= 0 ? FindPiece(model_.Piece()) : nullptr;
    const QRect piece = index >= 0 ? shell_.PieceRect(zone, index) : QRect();
    const QRect area = ToView(piece.isEmpty() ? shell_.ZoneRect(zone) : piece).adjusted(1, 1, -1, -1);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(kMark, kLinePx));
    painter.drawRect(area);
    const QString text = info ? UiText::tr(info->name)
                              : ZoneName(zone) + QStringLiteral(" · ") + ModeName(shell_.Spec().At(zone).mode);
    const int half = (painter.fontMetrics().height() + kTagPaddingPx) / 2 + 1;
    const int text_half = painter.fontMetrics().horizontalAdvance(text) / 2 + kTagPaddingPx;
    // Do lado de fora: em cima ou, encostado no alto, embaixo.
    const int y = area.top() >= 2 * half ? area.top() - half : area.bottom() + half;
    PaintTag(painter, QPoint(area.left() + text_half, y), text);
}

void EditOverlay::mousePressEvent(QMouseEvent* event) {
    pressed_at_ = event->position().toPoint();
    pressed_piece_ = PieceAt(pressed_at_);
    const Target target = TargetAt(pressed_at_);
    if (!pressed_piece_.isEmpty()) {
        model_.SelectPiece(pressed_piece_);
    } else if (target.valid) {
        model_.SelectZone(target.zone);
    }
}

void EditOverlay::mouseMoveEvent(QMouseEvent* event) {
    const QPoint pos = event->position().toPoint();
    if (!(event->buttons() & Qt::LeftButton)) {
        setCursor(PieceAt(pos).isEmpty() ? Qt::ArrowCursor : Qt::OpenHandCursor);
        return;
    }
    if (pressed_piece_.isEmpty() || (pos - pressed_at_).manhattanLength() < QApplication::startDragDistance()) {
        return;
    }
    const QString id = std::exchange(pressed_piece_, QString());
    SetDragging(true);
    // Solta fora da tela do DRAW = tirar da interface. Volta pelo desfazer ou pela aba Peças.
    const bool dropped = DragPiece(this, id);
    const bool outside = !rect().contains(mapFromGlobal(QCursor::pos()));
    SetDragging(false);
    if (!dropped && outside) {
        model_.RemovePiece(id);
    }
}

void EditOverlay::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(kPieceMime)) {
        SetDragging(true);
        event->acceptProposedAction();
    }
}

void EditOverlay::dragMoveEvent(QDragMoveEvent* event) {
    target_ = TargetAt(event->position().toPoint());
    event->setAccepted(target_.valid);
    update();
}

void EditOverlay::dragLeaveEvent(QDragLeaveEvent*) {
    SetDragging(false);
}

void EditOverlay::dropEvent(QDropEvent* event) {
    const Target target = TargetAt(event->position().toPoint());
    const QString id = QString::fromUtf8(event->mimeData()->data(kPieceMime));
    SetDragging(false);
    if (target.valid && FindPiece(id)) {
        event->acceptProposedAction();
        model_.Place(id, target.zone, target.at);
    }
}

} // namespace Draw::Creator
