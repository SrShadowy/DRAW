// Colar e soltar imagem na sala: a camada e pedida ao Host (so ele aloca ids) e, quando ela chega,
// os pixels vao como um delta comum (fatiado se for grande).

#include "coop_controller.hpp"

#include "../canvas/canvas_widget.hpp"
#include "../main_window/startmain.h"
#include "../../core/canvas/canvas.hpp"
#include "../../core/history/document_transaction.hpp"
#include "../../core/layers/layer.hpp"
#include "../../net/coop_edit_messages.hpp"
#include "../../net/coop_session.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <utility>

namespace Draw {

namespace {

// Nome dentro do limite do protocolo, sem cortar um caractere UTF-8 no meio.
std::string FitLayerName(const std::string& name) {
    if (name.size() <= Coop::kMaxLayerNameBytes) {
        return name;
    }
    size_t end = Coop::kMaxLayerNameBytes;
    while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) {
        --end;
    }
    return name.substr(0, end);
}

} // namespace

void CoopController::PasteLayer(const std::shared_ptr<Layer>& content) {
    if (!session_ || !session_canvas_ || !content) {
        return;
    }
    if (content->Type() != LayerType::Raster || content->IsLinework()) {
        NotifyThrottled(UiText::tr("Na sala só é possível colar camadas de pintura."));
        return;
    }
    if (session_->IsSpectator() ||
        (!session_->IsHost() && session_->Mode() == Coop::RoomMode::HostOnly)) {
        NotifyThrottled(UiText::tr("Você não pode criar camadas nesta sala."));
        return;
    }
    const std::string name = FitLayerName(content->Name());
    const Layer* active = session_canvas_->ActiveLayer();
    pending_pastes_.emplace_back(name, content);   // antes do pedido: no anfitriao a camada vem ja
    session_->RequestAddLayer(name, active ? active->Id() : -1);
}

void CoopController::FillPastedLayer(int layer_id) {
    Layer* layer = session_canvas_->FindLayerById(layer_id);
    if (pending_pastes_.empty() || !layer || layer->Name() != pending_pastes_.front().first) {
        return;
    }
    const std::shared_ptr<Layer> content = pending_pastes_.front().second;
    pending_pastes_.pop_front();

    // So os tiles dentro do canvas: o Host recusa o delta inteiro se houver um de fora.
    const int32_t cols = (session_canvas_->Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t rows = (session_canvas_->Height() + Tile::SIZE - 1) / Tile::SIZE;
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    for (int32_t ty = 0; ty < rows; ++ty) {
        for (int32_t tx = 0; tx < cols; ++tx) {
            const Tile* source = std::as_const(content->Grid()).GetTile(tx, ty);
            if (!source || source->IsCompletelyTransparent()) {
                continue;
            }
            Tile* target = layer->Grid().GetOrCreateTile(tx, ty);
            std::copy(source->Data(), source->Data() + Tile::PIXEL_COUNT, target->Data());
            target->MarkDirty(true);
            old_tiles.emplace(SparseGrid::MakeKey(tx, ty), nullptr);
        }
    }
    if (old_tiles.empty()) {
        return;
    }
    layer->BumpRevision();
    CanvasWidget* canvas = window_.GetCanvasWidget();
    auto tx = canvas->BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Colar imagem"));
    tx.CaptureOldTiles(layer_id, old_tiles);
    tx.Commit();
    canvas->CoopSubmitTransaction(tx);
    if (content->HasMask()) {
        FillPastedMask(*content, *layer);   // o mesmo gesto dos pixels
    }
    canvas->RecompositeAll();
}

} // namespace Draw
