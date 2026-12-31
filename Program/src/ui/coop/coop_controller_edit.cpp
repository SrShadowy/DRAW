// CoopController: edicao sincronizada e permissoes da sala (F14/C2, ficha 16 §6b).
// Separado de coop_controller.cpp (teto G5).

#include "coop_controller.hpp"
#include "../canvas/canvas_auto_shape_redraw.hpp"
#include "../canvas/canvas_busy_overlay.hpp"
#include "coop_dialogs.hpp"
#include "../../brush/brush_tile_stamper.hpp"
#include "../../net/coop_plane.hpp"
#include "../main_window/startmain.h"
#include "../../net/coop_host.hpp"
#include "../common/ui_text.hpp"

#include <QStatusBar>

namespace Draw {

namespace {
constexpr int kNoticeMs = 5000;
// Prévia do traço de outro participante numa máscara (RGBA): a cor da tinta dele não aparece no
// desenho, então a linha vai no vermelho com que a máscara é mostrada (canvas_mask_overlay).
constexpr quint32 kMaskStrokePreview = 0xEB2D3C82;
constexpr double kMaskRevealsBelow = 128;   // cor que esconde menos que isto aparece como borracha
constexpr int kCoopOkNoticeMs = 3000;
constexpr int kCoopWarnNoticeMs = 4500;
constexpr int kCoopStallNoticeMs = 6000;
constexpr int kCoopErrorNoticeMs = 6000;
// Pintar de claro na máscara mostra de novo: para quem assiste, é um traço de borracha.
bool RevealsMask(quint32 rgba) {
    const QColor c = QColor::fromRgb(static_cast<QRgb>(rgba >> 8));
    return MaskHideForColor(Color32(static_cast<uint8_t>(c.red()), static_cast<uint8_t>(c.green()),
                                    static_cast<uint8_t>(c.blue()), 255)) < kMaskRevealsBelow;
}
constexpr qint64 kRepeatNoticeMs = 1500;   // mesmo aviso repetido (cada movimento do mouse) nao inunda

QString DescribeLayerRefusal(Coop::RoomMode mode) {
    if (mode == Coop::RoomMode::HostOnly) {
        return UiText::tr("Nesta sala só o anfitrião mexe nas camadas.");
    }
    return UiText::tr("Só quem pode editar a camada (ou a pasta) faz isso nesta sala.");
}
} // namespace

void CoopController::AttachParticipantToggle(QAction* act, uint16_t peer_id, bool next_spectator) {
    const bool can_toggle = session_ && session_->IsHost() && peer_id != Coop::CoopHost::kHostPeerId;
    act->setEnabled(can_toggle);
    if (can_toggle) {
        connect(act, &QAction::triggered, this, [this, peer_id, next_spectator]() {
            if (session_) {
                session_->SetPeerSpectator(peer_id, next_spectator);
            }
        });
    }
}

void CoopController::AttachEditSession(Coop::CoopSession* session) {
    connect(session, &Coop::CoopSession::remoteStrokeBegan, this,
            [this](quint16 author, quint32 ref, int plane, double size_px, quint32 rgba, bool is_eraser,
                   const StrokeCopies& copies) {
                const bool on_mask = Coop::IsMaskPlane(plane);
                const quint32 shown = on_mask ? kMaskStrokePreview : rgba;
                const bool erases = is_eraser || (on_mask && RevealsMask(rgba));
                window_.GetCanvasWidget()->CoopStrokes().Begin(author, ref, size_px, shown, erases, copies);
                RepaintIfShowingSession();
            });
    connect(session, &Coop::CoopSession::remoteStrokePoints, this,
            [this](quint16 author, quint32 ref, const std::vector<StrokePoint>& points) {
                window_.GetCanvasWidget()->CoopStrokes().AddPoints(author, ref, points);
                RepaintIfShowingSession();
            });
    connect(session, &Coop::CoopSession::remoteStrokeEnded, this,
            [this](quint16 author, quint32 ref) {
                window_.GetCanvasWidget()->CoopStrokes().End(author, ref);
            });
    connect(session, &Coop::CoopSession::remoteStrokeCommitted, this,
            [this](quint16 author, quint32 ref) {
                window_.GetCanvasWidget()->CoopStrokes().ClearCommitted(author, ref);
                RepaintIfShowingSession();
            });
    AttachResumeSession(session);
}

void CoopController::InstallEditHooks() {
    window_.GetCanvasWidget()->CoopStrokes().Bind(session_canvas_.get());
    CanvasWidget::CoopEditHooks hooks;
    hooks.allow_stroke = [this](int layer_id) { return AllowStroke(layer_id); };
    hooks.stroke_begin = [this](int layer_id, const BrushParams& params, Color32 color,
                                const StrokePoint& first) {
        if (session_ && joined_ && ShowingSessionCanvas()) {
            // F41f: com simetria, as cópias vão no começo do traço e a sala acompanha os
            // retratos do gesto inteiro.
            const CanvasWidget* canvas = window_.GetCanvasWidget();
            const Layer* layer = session_canvas_->FindLayerById(layer_id);
            local_stroke_plane_ = layer && layer->PaintsOnMask() ? Coop::MaskPlaneOf(layer_id) : layer_id;
            local_stroke_ref_ =
                session_->BeginLocalStroke(local_stroke_plane_, params, color, first, canvas->LiveStrokeCopies());
            session_->TrackLocalStroke(local_stroke_ref_, local_stroke_plane_, &canvas->LiveStrokeOldTiles());
        }
    };
    hooks.stroke_point = [this](const StrokePoint& point) {
        if (session_ && local_stroke_ref_ != 0) {
            session_->AddLocalPoint(local_stroke_ref_, point);
        }
    };
    const auto end_stroke = [this](const Coop::OldTiles& old_tiles, bool join_previous) {
        if (session_ && local_stroke_ref_ != 0) {
            const ToolId tool = window_.GetCanvasWidget()->ActiveToolId();
            session_->NameNextEdit(ToolCategoryShortName(GetToolCategory(tool)));
            session_->EndLocalStroke(local_stroke_ref_, local_stroke_plane_, old_tiles, join_previous);
        }
        local_stroke_ref_ = 0;
    };
    hooks.stroke_end = [end_stroke](int /*layer_id*/, const Coop::OldTiles& old_tiles) { end_stroke(old_tiles, false); };
    hooks.joined_stroke_end = [end_stroke](int /*layer_id*/, const Coop::OldTiles& old_tiles) {
        end_stroke(old_tiles, true);
    };
    hooks.blocks_edit = [this](const QString& what) { return BlocksEdit(what); };
    hooks.linework_changed = [this](int layer_id, const LineworkChangeLog& log) {
        OnLocalLineworkEdit(layer_id, log);
    };
    hooks.in_session = [this]() { return session_ && joined_ && ShowingSessionCanvas(); };
    hooks.submit_delta = [this](int layer_id, const Coop::TileList& tiles, const Coop::OldTiles& old_tiles,
                                bool join_previous) {
        if (session_ && joined_ && ShowingSessionCanvas()) {
            // O passo local já foi gravado (Commit antes do envio): o nome dele vale na sala. A forma
            // automática é gravada só quando fica pronta, depois do primeiro envio dela.
            const CanvasWidget& canvas = *window_.GetCanvasWidget();
            const auto& steps = canvas.History().UndoItems();
            const bool drawing_shape = CanvasAutoShapeRedraw::Active(canvas);
            session_->NameNextEdit(drawing_shape    ? CanvasAutoShapeRedraw::kStepName
                                   : steps.empty() ? std::string()
                                                   : steps.back().description);
            session_->SubmitDelta(layer_id, tiles, old_tiles, join_previous);
        }
    };
    hooks.request_undo = [this]() {
        if (session_ && joined_ && ShowingSessionCanvas()) {
            if (session_->RequestUndo()) {
                window_.GetHistoryPanelWidget()->ScheduleRefresh();   // o pedido pode esperar o anfitrião
            } else {
                NotifyThrottled(UiText::tr("Nada para desfazer seu (ou outro participante alterou a área)."));
            }
        }
    };
    hooks.request_redo = [this]() {
        if (session_ && joined_ && ShowingSessionCanvas()) {
            if (session_->RequestRedo()) {
                window_.GetHistoryPanelWidget()->ScheduleRefresh();   // o pedido pode esperar o anfitrião
            } else {
                NotifyThrottled(UiText::tr("Nada para refazer (ou outro participante alterou a área)."));
            }
        }
    };
    hooks.paste_layer = [this](const std::shared_ptr<Layer>& content) { PasteLayer(content); };
    if (QPointer<Coop::CoopHost> host = qobject_cast<Coop::CoopHost*>(session_.data())) {
        hooks.resize_canvas = [host](int32_t width, int32_t height, CanvasAnchor anchor, double dpi) {
            return host && host->ResizeDocument(width, height, anchor, dpi);
        };
    }
    hooks.layers_changed = [this]() {
        window_.GetLayerPanelWidget()->RefreshList();
        OnLocalLayerEdit();
    };
    // F22: a sessão de liquify aberta antes da sala vira o passo dela aqui, fora da sala.
    CanvasLiquifyHandler::Apply(*window_.GetCanvasWidget());
    window_.GetCanvasWidget()->SetCoopEditHooks(std::move(hooks));
    window_.GetHistoryPanelWidget()->SetRoomSource([this]() { return RoomSteps(); });
    window_.GetBrushEngine().SetWetStateFromHost(session_ && !session_->IsHost());

    LayerPanelWidget::CoopLayerHooks layer_hooks = BuildLayerPanelHooks();
    LayerPanelWidget* panel = window_.GetLayerPanelWidget();
    panel->SetCoopHooks(std::move(layer_hooks));
    // Toda operacao do painel termina num destes sinais; a diferenca decide se algo mudou.
    for (const QMetaObject::Connection& c : panel_connections_) {
        disconnect(c);
    }
    panel_connections_ = {
        connect(panel, &LayerPanelWidget::layerChanged, this, &CoopController::OnLocalLayerEdit),
        connect(panel, &LayerPanelWidget::layerAppearanceChanged, this, &CoopController::OnLocalLayerEdit),
        connect(panel, &LayerPanelWidget::layerMetadataChanged, this, &CoopController::OnLocalLayerEdit),
    };
}

void CoopController::RemoveEditHooks() {
    window_.GetCanvasWidget()->CoopStrokes().Clear();
    window_.GetCanvasWidget()->SetCoopEditHooks({});
    window_.GetHistoryPanelWidget()->SetRoomSource({});
    window_.GetBrushEngine().SetWetStateFromHost(false);
    pending_pastes_.clear();
    window_.GetLayerPanelWidget()->SetCoopHooks({});
    for (const QMetaObject::Connection& c : panel_connections_) {
        disconnect(c);
    }
    panel_connections_.clear();
    layer_edit_timer_.stop();
}

void CoopController::OnLocalLayerEdit() {
    if (!session_ || !joined_ || !ShowingSessionCanvas() || applying_layer_change_) {
        return;
    }
    if (session_->CheckLocalLayerEdits()) {
        // Na hora, no mesmo evento: a mudanca recusada nem chega a ser desenhada.
        applying_layer_change_ = true;
        session_->RevertLocalLayerEdits();
        applying_layer_change_ = false;
        NotifyThrottled(DescribeLayerRefusal(session_->Mode()));
        return;
    }
    layer_edit_timer_.start();
}

void CoopController::FlushLayerEdits() {
    if (session_ && joined_) {
        session_->PublishLocalLayerEdits();
    }
}

bool CoopController::AllowStroke(int layer_id) {
    if (!session_ || !ShowingSessionCanvas()) {
        return true;   // outro documento: fora da sala, nada muda
    }
    if (joined_ && session_->CanEditLayer(layer_id)) {
        return true;
    }
    if (joined_ && !session_->IsActive()) {
        NotifyThrottled(UiText::tr("Aguarde: o canvas da sala está chegando."));
    } else if (session_->IsSpectator()) {
        NotifyThrottled(UiText::tr("Você está como espectador nesta sala."));
    } else if (session_->Mode() == Coop::RoomMode::HostOnly) {
        NotifyThrottled(UiText::tr("Nesta sala só o anfitrião pinta."));
    } else {
        NotifyThrottled(UiText::tr("Esta camada é de ") + NickOf(session_->OwnerOf(layer_id)) +
                        UiText::tr(". Pinte nas suas camadas (Nova camada no painel de Camadas)."));
    }
    return false;
}

bool CoopController::BlocksEdit(const QString& what) {
    if (!session_ || !joined_ || !ShowingSessionCanvas()) {
        return false;
    }
    NotifyThrottled(UiText::tr("\"%1\" ainda não sincroniza na sala.").arg(what));
    return true;
}

void CoopController::NotifyThrottled(const QString& message) {
    if (message == last_notice_ && notify_throttle_.elapsed() < kRepeatNoticeMs) {
        return;
    }
    last_notice_ = message;
    notify_throttle_.restart();
    window_.statusBar()->showMessage(message, kNoticeMs);
    if (CanvasBusyOverlay* overlay = window_.GetCanvasWidget()->BusyOverlay()) {
        if (!(overlay->IsBusy() && overlay->Source() == BusySource::General) &&
            overlay->ProgressPercent() < 0) {
            overlay->ShowNotice(message, BusyTone::Warning, kCoopOkNoticeMs, BusySource::Coop);
        }
    }
}

QString CoopController::NickOf(uint16_t peer_id) const {
    const auto it = peers_.find(peer_id);
    return (it != peers_.end()) ? QString::fromStdString(it->second.nick) : UiText::tr("anfitrião");
}

void CoopController::OnTilesChanged(int layer_id, const Coop::TileList& tiles) {
    if (!ShowingSessionCanvas() || tiles.empty()) {
        return;
    }
    CanvasWidget* canvas = window_.GetCanvasWidget();
    // F22d: gesto de liquify em andamento nessa camada (ver CanvasLiquifyHandler::RoomChangedTiles).
    CanvasLiquifyHandler::RoomChangedTiles(*canvas, layer_id, tiles, session_ && session_->IsHost());
    canvas->UpdateCompositeTiles(tiles);
    canvas->update();
    window_.GetLayerPanelWidget()->UpdateThumbnails();
    window_.GetHistoryPanelWidget()->ScheduleRefresh();
}

void CoopController::OnLayersChanged(int select_layer_id) {
    if (!ShowingSessionCanvas()) {
        return;
    }
    LayerPanelWidget* panel = window_.GetLayerPanelWidget();
    applying_layer_change_ = true;   // RefreshList/recompor nao sao edicao local
    if (select_layer_id >= 0) {
        const int idx = session_canvas_->FindLayerIndexById(select_layer_id);
        if (idx >= 0) {
            session_canvas_->SetActiveLayerIndex(static_cast<size_t>(idx));
            panel->SelectionState().SelectSingle(select_layer_id);
        }
    }
    panel->RefreshList();
    window_.GetCanvasWidget()->RecompositeAll();   // ordem/visibilidade/opacidade podem ter mudado
    applying_layer_change_ = false;
    if (select_layer_id >= 0) {
        FillPastedLayer(select_layer_id);
    }
}

void CoopController::OnOwnersChanged() {
    if (ShowingSessionCanvas()) {
        window_.GetLayerPanelWidget()->RefreshList();
    }
}

void CoopController::OnRoomModeChanged(int mode) {
    RefreshUi();
    const QString msg = UiText::tr("Modo da sala: ") + Coop::DescribeRoomMode(static_cast<Coop::RoomMode>(mode));
    window_.statusBar()->showMessage(msg, kNoticeMs);
    OnNetworkNotice(Coop::NetworkNoticeKind::Ok, msg, -1);
}

void CoopController::OnEditRejected(const QString& reason) {
    pending_pastes_.clear();   // o pedido de camada pode ter sido o recusado
    window_.statusBar()->showMessage(reason, kNoticeMs);
    OnNetworkNotice(Coop::NetworkNoticeKind::Slow, reason, -1);
}

void CoopController::OnNetworkNotice(Coop::NetworkNoticeKind kind, const QString& text,
                                     int progress_percent) {
    CanvasWidget* canvas = window_.GetCanvasWidget();
    CanvasBusyOverlay* overlay = canvas ? canvas->BusyOverlay() : nullptr;
    if (!overlay) {
        return;
    }
    const bool general_busy = overlay->IsBusy() && overlay->Source() == BusySource::General;
    const bool critical = kind == Coop::NetworkNoticeKind::Loading ||
                          kind == Coop::NetworkNoticeKind::Progress ||
                          kind == Coop::NetworkNoticeKind::Unstable ||
                          kind == Coop::NetworkNoticeKind::Reconnecting ||
                          kind == Coop::NetworkNoticeKind::Disconnected;
    if (general_busy && !critical) {
        return;
    }

    switch (kind) {
        case Coop::NetworkNoticeKind::Loading:
            overlay->ShowBusy(text, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
        case Coop::NetworkNoticeKind::Progress:
            overlay->ShowProgress(text, progress_percent, BusyTone::Info, BusySource::Coop);
            if (progress_percent >= 100) {
                overlay->repaint();
            }
            break;
        case Coop::NetworkNoticeKind::Ok:
            net_stalled_ = false;
            SyncPerfMonitor();
            overlay->ShowNotice(text, BusyTone::Info, kCoopOkNoticeMs, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
        case Coop::NetworkNoticeKind::Slow:
            net_stalled_ = false;
            SyncPerfMonitor();
            overlay->ShowNotice(text, BusyTone::Warning, kCoopWarnNoticeMs, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
        case Coop::NetworkNoticeKind::Unstable:
            net_stalled_ = true;
            SyncPerfMonitor();
            overlay->ShowNotice(text, BusyTone::Warning, kCoopStallNoticeMs, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
        case Coop::NetworkNoticeKind::Reconnecting:
            // Não trava a tela: dá para continuar pintando, as ações ficam na fila.
            net_stalled_ = true;
            SyncPerfMonitor();
            overlay->ShowNotice(text, BusyTone::Warning, kCoopStallNoticeMs, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
        case Coop::NetworkNoticeKind::Disconnected:
            overlay->ShowNotice(text, BusyTone::Error, kCoopErrorNoticeMs, BusySource::Coop);
            window_.statusBar()->showMessage(text, kNoticeMs);
            break;
    }
}

void CoopController::OnNetworkLatencyUpdated(int rtt_ms, int sync_ms) {
    last_rtt_ms_ = rtt_ms;
    last_sync_ms_ = sync_ms;
    net_stalled_ = false;
    SyncPerfMonitor();
}

void CoopController::SyncPerfMonitor() {
    CanvasWidget* canvas = window_.GetCanvasWidget();
    if (!canvas) {
        return;
    }
    const bool active = (session_ != nullptr) && joined_;
    canvas->PerfMonitor().SetCoopNetworkState(
        active, static_cast<int>(peers_.size()), last_rtt_ms_, last_sync_ms_, net_stalled_);
}

} // namespace Draw
