// Arrastar na mesa: a referência, os puxadores dela, a parte ligada do desenho, linhas e recorte.
#include "reference_card.hpp"
#include "reference_desk.hpp"

#include "../canvas/canvas_widget.hpp"
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineF>
#include <algorithm>

namespace Draw {

namespace {

constexpr double kDragStartPx = 3;
constexpr double kMinLinkPx = 8;          // no desenho
constexpr double kMinLinePart = 0.02;     // menor que isto foi só um clique
constexpr double kWheelZoom = 1.15;

QPointF Clamped(const QPointF& uv) {
    return {std::clamp(uv.x(), 0.0, 1.0), std::clamp(uv.y(), 0.0, 1.0)};
}

} // namespace

bool ReferenceDesk::PressCard(size_t index, const QPointF& global, Qt::KeyboardModifiers modifiers) {
    if (canvas_.ModifierHeld(ModifierFunction::Pan, modifiers)) {
        return false;   // andar com a vista também por cima dela
    }
    pressed_at_ = Local(global);
    moved_ = false;
    if (would_pick_ && would_pick_(modifiers)) {
        gesture_ = Gesture::Pick;
        picked_.reset();
        pick_index_ = index;
        PickAt(global);
        return true;
    }
    start_ = cards_[index]->Item();
    const auto grip = static_cast<int>(index) == selected_ ? cards_[index]->Grips().At(pressed_at_) : ReferenceGrips::Hit{};
    // Escolher traz para a frente, e o cartão de cima passa a ser este: o arrasto segue pela mesa.
    Select(static_cast<int>(index));
    cards_.back()->setFocus(Qt::MouseFocusReason);
    gesture_ = Gesture::Body;
    if (mode_ != Mode::None) {
        const QPointF uv = Clamped(ReferenceUvAt(start_, pressed_at_));
        gesture_ = mode_ == Mode::Line ? Gesture::Line : Gesture::Crop;
        crop_ = QRectF(uv, QSizeF());
    } else if (grip.kind == ReferenceGrips::Kind::Corner) {
        gesture_ = Gesture::Corner;
        anchor_ = ReferenceCorner(start_, (grip.corner + 2) % ReferenceGrips::kCorners);
    } else if (grip.kind == ReferenceGrips::Kind::Turn) {
        gesture_ = Gesture::Turn;
    }
    bar_->hide();
    return true;
}

void ReferenceDesk::PressLink(const QPointF& global, bool resize) {
    if (selected_ < 0) {
        return;
    }
    pressed_at_ = Local(global);
    moved_ = false;
    start_link_ = Board().At(static_cast<size_t>(selected_)).link;
    gesture_ = resize ? Gesture::LinkResize : Gesture::LinkMove;
}

void ReferenceDesk::MovePointer(const QPointF& global, Qt::KeyboardModifiers modifiers) {
    if (gesture_ == Gesture::Pick) {
        PickAt(global);
        return;
    }
    if (gesture_ == Gesture::None || selected_ < 0) {
        return;
    }
    const QPointF now = Local(global);
    if (!moved_) {
        if (QLineF(now, pressed_at_).length() < kDragStartPx) {
            return;
        }
        moved_ = true;
        desk_->undo.Keep(desk_->board);
    }
    const auto index = static_cast<size_t>(selected_);
    if (gesture_ == Gesture::Crop) {
        crop_.setBottomRight(Clamped(ReferenceUvAt(start_, now)));
        cards_[index]->SetCrop(crop_);
        return;
    }
    ReferenceItem item = desk_->board.At(index);
    if (gesture_ == Gesture::Line) {
        item.lines = start_.lines;
        item.lines.append(QLineF(Clamped(ReferenceUvAt(start_, pressed_at_)), Clamped(ReferenceUvAt(start_, now))));
    } else if (gesture_ == Gesture::LinkMove) {
        item.link = start_link_.translated(ToCanvas(now) - ToCanvas(pressed_at_));
    } else if (gesture_ == Gesture::LinkResize) {
        // A proporção é a da referência: é o que faz um ponto dela cair no ponto certo do desenho.
        const double grown = start_link_.width() + (ToCanvas(now) - ToCanvas(pressed_at_)).x();
        const double width = std::max(kMinLinkPx, grown);
        item.link.setSize(start_link_.size() * (width / start_link_.width()));
    } else {
        ReferenceItem shown = start_;
        if (gesture_ == Gesture::Body) {
            shown.center += now - pressed_at_;
        } else if (gesture_ == Gesture::Corner) {
            const double reach = std::max(1.0, QLineF(anchor_, pressed_at_).length());
            const double least = ReferenceBoard::kMinItemScale / start_.scale;
            const double ratio = std::max(least, QLineF(anchor_, now).length() / reach);
            shown.scale *= ratio;
            shown.center = anchor_ + (start_.center - anchor_) * ratio;
        } else {
            const double turned = QLineF(start_.center, pressed_at_).angle() - QLineF(start_.center, now).angle();
            shown.rotation_deg = SnapReferenceTurn(NormalizeReferenceAngle(start_.rotation_deg + turned),
                                                   modifiers.testFlag(Qt::ShiftModifier));
        }
        item = FromScreen(std::move(shown));
    }
    desk_->board.Replace(index, std::move(item));
    Changed();
}

void ReferenceDesk::ReleasePointer(const QPointF& global) {
    const Gesture ended = std::exchange(gesture_, Gesture::None);
    if (ended == Gesture::Pick) {
        if (picked_) {
            emit colorPicked(*picked_);
        }
        return;
    }
    if (selected_ < 0) {
        return;
    }
    const auto index = static_cast<size_t>(selected_);
    if (ended == Gesture::Crop) {
        cards_[index]->SetCrop(QRectF());
        mode_ = Mode::None;
        ReferenceItem item = desk_->board.At(index);
        CropReference(item, crop_.normalized());
        desk_->board.Replace(index, std::move(item));
        Changed();
        return;
    }
    if (ended == Gesture::Line && moved_ && desk_->board.At(index).lines.last().length() < kMinLinePart) {
        desk_->undo.Undo(desk_->board);
        Changed();
        return;
    }
    // Largada em cima do quadro, volta para ele.
    if (ended == Gesture::Body && moved_ && give_back_ && give_back_(start_, global)) {
        RemoveSelected();
        return;
    }
    Layout();
}

void ReferenceDesk::PickAt(const QPointF& global) {
    const ReferenceItem& shown = cards_[pick_index_]->Item();
    const QColor color = ReferenceColorAt(shown, ReferenceUvAt(shown, Local(global)));
    if (color.isValid()) {
        picked_ = Color32(static_cast<uint8_t>(color.red()), static_cast<uint8_t>(color.green()),
                          static_cast<uint8_t>(color.blue()));
        emit colorPreviewed(*picked_);
    }
}

void ReferenceDesk::HoverCard(size_t index, const QPointF& global) {
    ReferenceCard& card = *cards_[index];
    const ReferenceItem& item = card.Item();
    const QPointF at = Local(global);
    const auto grip = static_cast<int>(index) == selected_ ? card.Grips().At(at) : ReferenceGrips::Hit{};
    if (would_pick_ && would_pick_(Qt::NoModifier)) {
        card.setCursor(Qt::CrossCursor);
    } else if (grip.kind == ReferenceGrips::Kind::Corner) {
        card.setCursor(grip.corner % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    } else if (grip.kind == ReferenceGrips::Kind::Turn) {
        card.setCursor(Qt::PointingHandCursor);
    } else {
        card.setCursor(mode_ != Mode::None && static_cast<int>(index) == selected_ ? Qt::CrossCursor : Qt::SizeAllCursor);
    }
    const QPointF uv = ReferenceUvAt(item, at);
    if (!ReferenceCovers(item, at) || item.IsNote()) {
        SetDrawingDot(std::nullopt);
        return;
    }
    if (item.IsLinked()) {
        SetDrawingDot(item.link.topLeft() + QPointF(uv.x() * item.link.width(), uv.y() * item.link.height()),
                      ReferenceColorAt(item, uv));
    }
    emit pointed(item, uv);
}

void ReferenceDesk::LeaveCard() {
    SetDrawingDot(std::nullopt);
}

// A caneta no desenho: a bolinha aparece no mesmo ponto das referências ligadas ali.
void ReferenceDesk::PointDrawing(const QPointF& canvas_point) {
    if (!shown_) {
        return;
    }
    SetDrawingDot(std::nullopt);
    bool told = false;
    for (size_t i = cards_.size(); i-- > 0;) {
        const ReferenceItem& item = cards_[i]->Item();
        if (!item.IsLinked() || !item.link.contains(canvas_point)) {
            cards_[i]->SetDot(std::nullopt);
            continue;
        }
        const QPointF uv((canvas_point.x() - item.link.x()) / item.link.width(),
                         (canvas_point.y() - item.link.y()) / item.link.height());
        cards_[i]->SetDot(uv);
        if (!told) {
            told = true;
            emit pointed(item, uv);
        }
    }
}

bool ReferenceDesk::WheelCard(size_t index, const QPointF& global, int steps) {
    const ReferenceItem& shown = cards_[index]->Item();
    if (!shown.pinned || shown.IsNote()) {
        return false;
    }
    ReferenceItem item = desk_->board.At(index);
    ZoomInsideReference(item, steps > 0 ? kWheelZoom : 1 / kWheelZoom, Clamped(ReferenceUvAt(shown, Local(global))));
    desk_->board.Replace(index, std::move(item));
    Changed();
    return true;
}

void ReferenceDesk::PressKey(const QKeyEvent& key) {
    if (key.matches(QKeySequence::Undo)) {
        Undo();
    } else if (key.matches(QKeySequence::Redo)) {
        Redo();
    } else if (key.matches(QKeySequence::Delete)) {
        RemoveSelected();
    } else if (const QImage image = QGuiApplication::clipboard()->image(); !image.isNull()) {
        ReferenceItem pasted;
        pasted.image = image;
        Put(std::move(pasted));
    }
}

} // namespace Draw
