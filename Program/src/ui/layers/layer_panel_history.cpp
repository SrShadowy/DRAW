// LayerPanelWidget: reação ao historyChanged do canvas. Separado de layer_panel_widget.cpp (teto G5).

#include "layer_panel_widget.hpp"
#include <QTimer>

namespace Draw {

void LayerPanelWidget::OnHistoryChanged() {
    if (!canvas_) {
        RefreshList();
        return;
    }
    const Layer* active = canvas_->ActiveLayer();
    selection_state_.PruneMissing(*canvas_, active ? active->Id() : 0);
    if (LayerRowBuilder::CaptureRowStates(*this, *canvas_) != row_states_) {
        RefreshList();
        return;
    }
    // Traço, balde, filtro: nada do que as linhas mostram mudou. Ficam os mesmos widgets; só as
    // miniaturas e os controles da camada ativa são conferidos, como o RefreshList faria.
    ScheduleThumbnailRefresh();
    SyncActiveLayerControls(canvas_->ActiveLayer());
}

void LayerPanelWidget::ScheduleThumbnailRefresh() {
    if (thumbnails_refresh_pending_) {
        return;
    }
    // Na volta do laço de eventos: o strokeFinished que costuma vir logo depois do historyChanged já
    // chama UpdateThumbnails, e as duas varreduras viram uma.
    thumbnails_refresh_pending_ = true;
    QTimer::singleShot(0, this, [this]() {
        if (thumbnails_refresh_pending_) {
            UpdateThumbnails();
        }
    });
}

} // namespace Draw
