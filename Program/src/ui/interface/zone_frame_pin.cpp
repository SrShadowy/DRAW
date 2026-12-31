// O alfinete da zona: na coluna de painéis, no cabeçalho do primeiro; nas outras, no fim das peças.
#include "zone_frame.hpp"

#include "../common/ui_text.hpp"
#include "panel_box.hpp"
#include "piece_icons.hpp"
#include <algorithm>

namespace Draw::Zones {

namespace {

QString PinHint(bool horizontal, PinState state) {
    if (horizontal) {
        return state == PinState::Held ? UiText::tr("Soltar: esta barra volta a se esconder")
                                       : UiText::tr("Prender: esta barra fica sempre à vista");
    }
    return state == PinState::Held ? UiText::tr("Soltar: a coluna volta a sumir sozinha")
                                   : UiText::tr("Prender: a coluna fica sempre aberta");
}

} // namespace

void ZoneFrame::MakePin() {
    pin_ = new PieceButton(QStringLiteral("alfinete"), QString(), QString(), this);
    pin_->setObjectName(QStringLiteral("zonePin"));
    pin_->setCheckable(true);
    pin_->hide();
    connect(pin_, &QToolButton::clicked, this, &ZoneFrame::pinToggled);
}

void ZoneFrame::SetPin(PinState state) {
    pin_state_ = state;
    PanelBox* first_box = nullptr;
    for (const ShownPiece& piece : shown_) {
        auto* box = qobject_cast<PanelBox*>(piece.widget.data());
        if (box && !first_box) {
            first_box = box;
            connect(box, &PanelBox::pinToggled, this, &ZoneFrame::pinToggled, Qt::UniqueConnection);
            box->SetPin(state, PinHint(false, state));
        }
    }
    pin_->setVisible(state != PinState::None && !first_box);
    pin_->setChecked(state == PinState::Held);
    pin_->setToolTip(PinHint(IsHorizontal(id_), state));
    pin_->setAccessibleName(pin_->toolTip());
}

// O que o alfinete ocupa no comprimento da zona, quando fica entre as peças.
int ZoneFrame::PinLength() const {
    if (pin_->isHidden()) {
        return 0;
    }
    const QSize size = pin_->sizeHint();
    return (IsHorizontal(id_) ? size.width() : size.height()) + kGapPx;
}

} // namespace Draw::Zones
