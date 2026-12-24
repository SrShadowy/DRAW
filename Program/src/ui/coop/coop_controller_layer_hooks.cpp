// CoopController — ganchos do painel de camadas na sala (pedidos ao Host, dono de cada camada e
// transferência). Separado de coop_controller_edit.cpp (teto G5).
#include "coop_controller.hpp"
#include "coop_dialogs.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../main_window/startmain.h"
#include "../../net/coop_host.hpp"
#include "../common/ui_text.hpp"
#include <QStatusBar>

namespace Draw {

namespace {

// Quanto tempo o aviso "Camada passada para..." fica na barra de status.
constexpr int kTransferNoticeMs = 5000;

} // namespace

LayerPanelWidget::CoopLayerHooks CoopController::BuildLayerPanelHooks() {
    LayerPanelWidget::CoopLayerHooks layer_hooks;
    layer_hooks.in_session = [this]() { return session_ && joined_ && ShowingSessionCanvas(); };
    layer_hooks.add_layer = [this](const std::string& name, int above_layer_id) {
        if (session_) {
            session_->RequestAddLayer(name, above_layer_id);
        }
    };
    layer_hooks.merge_down = [this](int layer_id) {
        if (session_) {
            session_->RequestMergeDown(layer_id);
        }
    };
    layer_hooks.duplicate = [this](int layer_id) {
        if (session_) {
            session_->RequestDuplicate(layer_id);
        }
    };
    layer_hooks.merge_shown = [this](bool flatten) {
        if (session_) {
            session_->RequestMergeShown(flatten);
        }
    };
    layer_hooks.add_linework_layer = [this](const std::string& name, int above_layer_id) {
        if (session_) {
            session_->RequestAddLayer(name, above_layer_id, LayerType::VectorLinework);
        }
    };
    layer_hooks.allow_edit = [this](int layer_id) { return AllowStroke(layer_id); };
    layer_hooks.mask_edited = [this](const HistoryItem& step) { SubmitMaskEdit(step); };
    layer_hooks.notify_blocked = [this](const QString& what) {
        NotifyThrottled(UiText::tr("\"%1\" ainda não sincroniza na sala.").arg(what));
    };
    layer_hooks.owner_of = [this](int layer_id, QColor& color, QString& nick) {
        if (!session_) {
            return false;
        }
        const uint16_t owner = session_->OwnerOf(layer_id);
        color = CoopPeerQColor(Coop::PeerColorFor(owner));
        nick = NickOf(owner);
        return true;
    };
    if (session_ && session_->IsHost()) {
        layer_hooks.transfer_targets = [this]() {
            std::vector<std::pair<uint16_t, QString>> targets;
            for (const auto& [id, peer] : peers_) {
                if (id != Coop::CoopHost::kHostPeerId) {
                    targets.emplace_back(id, QString::fromStdString(peer.nick));
                }
            }
            return targets;
        };
        layer_hooks.transfer = [this](int layer_id, uint16_t peer_id) {
            if (auto* host = qobject_cast<Coop::CoopHost*>(session_.data())) {
                host->TransferLayer(layer_id, peer_id);
                window_.statusBar()->showMessage(UiText::tr("Camada passada para ") + NickOf(peer_id) + ".", kTransferNoticeMs);
            }
        };
    }
    return layer_hooks;
}

} // namespace Draw
