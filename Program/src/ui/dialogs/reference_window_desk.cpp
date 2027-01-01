// O quadro e a mesa em volta do desenho: mandar, receber e ver de perto.
#include "reference_window.h"
#include "ui_reference_window.h"

#include "../canvas/canvas_widget.hpp"
#include "../references/reference_desk.hpp"
#include "../references/reference_detail.hpp"
#include <QSignalBlocker>
#include <utility>

using Draw::ReferenceItem;

namespace {

// Embaixo, do lado das cores: longe do quadro, que abre em cima.
constexpr QSize kDetailSize(400, 260);
const QString kDetailKey = QStringLiteral("detail");

} // namespace

void reference_window::SetDesk(Draw::ReferenceDesk &desk)
{
    desk_ = &desk;
    const auto refresh = [this]() {
        const QSignalBlocker quiet(ui->btnDesk);
        ui->btnDesk->setVisible(desk_->Board().Count() > 0);
        ui->btnDesk->setChecked(desk_->Shown());
        ui->btnWholeDesk->setVisible(desk_->Board().Count() > 0);
    };
    connect(&desk, &Draw::ReferenceDesk::changed, this, refresh);
    connect(&desk, &Draw::ReferenceDesk::detailWanted, this, &reference_window::ShowDetail);
    connect(&desk, &Draw::ReferenceDesk::pointed, this, [this](const ReferenceItem &item, const QPointF &uv) {
        if (detail_) {
            detail_->Point(item, uv);
        }
    });
    refresh();
}

void reference_window::FollowTones()
{
    const bool on = canvas_ && canvas_->IsTonesView();
    const QSignalBlocker quiet(ui->btnTones);
    ui->btnTones->setChecked(on);
    if (std::exchange(tones_, on) != on) {
        RepaintBoard();
    }
}

ReferenceItem reference_window::InView(ReferenceItem item) const
{
    item.center = ViewPointOf(item.center);
    item.scale *= zoom_;
    item.rotation_deg += rotation_deg_;
    return item;
}

void reference_window::SendToDesk()
{
    if (desk_ && selected_ >= 0) {
        desk_->Put(board_.At(static_cast<size_t>(selected_)));
        RemoveSelectedImage();   // muda de lugar: clicar de novo não pode encher a mesa de cópias
    }
}

// Levada para fora do quadro, ela já aparece na mesa, debaixo da caneta; voltando, some de lá.
void reference_window::CarryOutside(const QPointF &global)
{
    if (!desk_ || !canvas_) {
        return;
    }
    const bool over_window = rect().contains(mapFromGlobal(global).toPoint());
    const bool over_canvas = canvas_->rect().contains(canvas_->mapFromGlobal(global).toPoint());
    if (!over_window && over_canvas) {
        desk_->Carry(InView(board_.At(static_cast<size_t>(selected_))), global);
    } else if (over_window) {
        desk_->DropCarried(false);
    }
}

bool reference_window::Receive(const ReferenceItem &item, std::optional<QPointF> global)
{
    const QPointF pos = global ? QPointF(ui->imageView->mapFromGlobal(*global)) : ViewCenter();
    if (global && (!isVisible() || !ui->imageView->isVisible() || !ui->imageView->rect().contains(pos.toPoint()))) {
        return false;
    }
    ReferenceItem back = item;
    back.center = global ? BoardPointAt(pos) : PlacementForNewImage();
    back.scale = item.scale / zoom_;
    back.rotation_deg = Draw::NormalizeReferenceAngle(item.rotation_deg - rotation_deg_);
    back.link = QRectF();   // o que é da mesa fica na mesa
    back.pinned = back.overlay = back.grid = false;
    back.lines.clear();
    back.inner_zoom = 1;
    back.inner_at = QPointF();
    undo_.Keep(board_);
    const auto index = board_.Insert(std::move(back));
    SelectImage(static_cast<int>(*index));
    return true;
}

void reference_window::ShowDetail(bool on)
{
    if (!host_ || !canvas_) {
        return;
    }
    if (!detail_) {
        detail_ = new Draw::ReferenceDetail(this, *canvas_);
        detail_dock_ = new Draw::ReferenceDock(*detail_, detail_->Header(), detail_->View(), *host_, *canvas_);
        Draw::ReferenceDock::Place place;
        place.corner = Qt::BottomRightCorner;
        place.size = kDetailSize;
        if (const QJsonObject saved = shelf_ ? shelf_->Window()[kDetailKey].toObject() : QJsonObject(); !saved.isEmpty()) {
            place = Draw::ReferenceDock::Place::FromJson(saved);
        }
        place.keep_open = true;
        detail_dock_->SetPlace(place);
        detail_dock_->Attach();
        connect(detail_dock_, &Draw::ReferenceDock::placeChanged, this, &reference_window::RememberPlaces);
        connect(detail_, &Draw::ReferenceDetail::closed, this, [this]() { ShowDetail(false); });
    }
    detail_->setVisible(on);
    if (on) {
        detail_->raise();
        if (selected_ >= 0 && !board_.At(static_cast<size_t>(selected_)).IsNote()) {
            detail_->Point(board_.At(static_cast<size_t>(selected_)), QPointF(0.5, 0.5));
        }
    }
    const QSignalBlocker quiet(ui->btnDetail);
    ui->btnDetail->setChecked(on);
    if (desk_) {
        desk_->SetDetailShown(on);
    }
}

void reference_window::TellDetail(const QPointF &view_pos)
{
    const QPointF at = BoardPointAt(view_pos);
    const int hit = detail_ && detail_->isVisible() ? board_.HitTest(at) : -1;
    if (hit >= 0 && !board_.At(static_cast<size_t>(hit)).IsNote()) {
        const ReferenceItem &item = board_.At(static_cast<size_t>(hit));
        detail_->Point(item, Draw::ReferenceUvAt(item, at));
    }
}
