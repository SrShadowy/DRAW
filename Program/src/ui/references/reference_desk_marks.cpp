// O que as referências soltas mostram no desenho, e levar a vista até elas.
#include "reference_card.hpp"
#include "reference_desk.hpp"

#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include <QInputDialog>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

constexpr double kOneMargin = 0.6;      // uma só: com folga em volta
constexpr double kAllMargin = 0.92;
constexpr double kFitMaxZoom = 8;
constexpr double kOverlayOpacity = 0.45;
constexpr double kLinkLinePx = 2;
constexpr double kThreadGap = 3.5;      // em larguras da linha

} // namespace

void ReferenceDesk::LookAtAll() {
    const auto& document = canvas_.GetCanvas();
    QRectF all(QPointF(), document ? QSizeF(document->Width(), document->Height()) : QSizeF());
    for (size_t i = 0; shown_ && i < Board().Count(); ++i) {
        all = Board().At(i).pinned ? all : all.united(Board().ItemBounds(i));
    }
    FitView(all, kAllMargin);
}

void ReferenceDesk::AskName() {
    if (selected_ < 0) {
        return;
    }
    bool ok = false;
    const int asked = selected_;
    const QString name = QInputDialog::getText(&canvas_, UiText::tr("Nome da referência"), UiText::tr("Nome:"), QLineEdit::Normal,
                                               Board().At(static_cast<size_t>(selected_)).name, &ok);
    if (ok && asked == selected_) {
        Edit([&name](ReferenceItem& item) { item.name = name.trimmed(); });
    }
}

// Da referência à parte ligada, parando na borda dela.
void ReferenceDesk::PaintThread(QPainter& painter, size_t index, const QTransform& canvas_to_screen) const {
    const QRectF& link = Board().At(index).link;
    const QPointF from = cards_[index]->Item().center;
    const QPointF to = canvas_to_screen.map(link.center());
    const double middle = (from.x() + to.x()) / 2;
    QPainterPath thread(from);
    thread.cubicTo(QPointF(middle, from.y()), QPointF(middle, to.y()), to);
    QPainterPath outside;
    outside.addRect(QRectF(canvas_.rect()));
    outside.addPolygon(canvas_to_screen.map(QPolygonF(link)));
    QPen dotted(QColor(Theme::Active().colors.brand.primary_action), kLinkLinePx, Qt::CustomDashLine, Qt::RoundCap);
    dotted.setDashPattern({0.1, kThreadGap});
    painter.save();
    painter.setClipPath(outside, Qt::IntersectClip);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(dotted);
    painter.drawPath(thread);
    painter.restore();
}

void ReferenceDesk::LookAt(size_t index) {
    const ReferenceItem& item = Board().At(index);
    if (item.IsNote() && !item.pinned) {
        Select(static_cast<int>(index));
        WriteNote();
    } else if (item.IsLinked()) {
        FitView(item.link, kOneMargin);
    } else if (!item.pinned) {
        FitView(Board().ItemBounds(index), kOneMargin);
    }
}

void ReferenceDesk::FitView(const QRectF& canvas_area, double margin) {
    if (canvas_area.isEmpty()) {
        return;
    }
    const double zoom = std::min(canvas_.width() / canvas_area.width(), canvas_.height() / canvas_area.height());
    canvas_.SetZoom(static_cast<float>(std::min(kFitMaxZoom, zoom * margin)));
    canvas_.SetPan(static_cast<float>(canvas_area.center().x()), static_cast<float>(canvas_area.center().y()));
}

void ReferenceDesk::SetDrawingDot(const std::optional<QPointF>& canvas_point, const QColor& color) {
    drawing_dot_color_ = color;
    if (drawing_dot_ == canvas_point) {
        return;
    }
    constexpr int kRoom = static_cast<int>(kTwinDotPx) + 3;
    for (const auto& dot : {std::exchange(drawing_dot_, canvas_point), canvas_point}) {
        if (dot) {
            canvas_.update(QRect(ToScreen(*dot).toPoint() - QPoint(kRoom, kRoom), QSize(2 * kRoom, 2 * kRoom)));
        }
    }
}

// Por cima do desenho, em coordenadas de tela: o que cada ligada aponta.
void ReferenceDesk::PaintMarks(QPainter& painter, const QTransform& canvas_to_screen) const {
    if (!shown_ || cards_.empty() || cards_.size() != Board().Count()) {
        return;
    }
    const QColor accent(Theme::Active().colors.brand.primary_action);
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    for (size_t i = 0; i < cards_.size(); ++i) {
        const ReferenceItem& item = Board().At(i);
        if (!item.IsLinked()) {
            continue;
        }
        painter.save();
        painter.setTransform(canvas_to_screen);
        if (item.overlay) {
            ReferenceItem over = item;
            over.center = item.link.center();
            over.scale = item.link.width() / item.Size().width();
            over.rotation_deg = 0;
            over.grid = false;
            over.lines.clear();
            painter.setOpacity(kOverlayOpacity);
            // Os tons são feitos já no tamanho da tela: a parte ligada pode ter milhares de pixels.
            painter.resetTransform();
            const QRect seen = canvas_to_screen.mapRect(item.link).toAlignedRect() & canvas_.rect();
            PaintToned(painter, seen, canvas_.IsTonesView(), [&](QPainter& into) {
                into.setTransform(canvas_to_screen, true);
                PaintReference(into, over);
            });
            painter.setTransform(canvas_to_screen);
            painter.setOpacity(1);
        }
        PaintReferenceLines(painter, item, item.link);
        const bool chosen = static_cast<int>(i) == selected_;
        QPen edge(accent, kLinkLinePx, chosen ? Qt::SolidLine : Qt::DashLine);
        edge.setCosmetic(true);
        painter.setPen(edge);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(item.link);
        painter.restore();
        if (chosen) {
            PaintThread(painter, i, canvas_to_screen);
        }
    }
    if (drawing_dot_) {
        PaintTwinDot(painter, canvas_to_screen.map(*drawing_dot_), drawing_dot_color_);
    }
    painter.restore();
}

} // namespace Draw
