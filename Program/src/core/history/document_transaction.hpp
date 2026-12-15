#pragma once

#include "../base/types.hpp"
#include "../canvas/canvas.hpp"
#include "history_manager.hpp"
#include <map>
#include <unordered_map>
#include <string>
#include <memory>
#include <cstdint>

namespace Draw {

class DocumentTransaction {
public:
    DocumentTransaction(Canvas& canvas, HistoryManager& history, std::string description, DocumentTransaction* parent = nullptr);
    ~DocumentTransaction();

    DocumentTransaction(const DocumentTransaction&) = delete;
    DocumentTransaction& operator=(const DocumentTransaction&) = delete;

    DocumentTransaction(DocumentTransaction&& other) noexcept;
    DocumentTransaction& operator=(DocumentTransaction&& other) noexcept;

    void TouchTile(int layer_id, int32_t tx, int32_t ty);
    void TouchTile(int layer_id, uint64_t key);
    void TouchPixel(int layer_id, int32_t x, int32_t y);
    void TouchRect(int layer_id, const RectI& rect);

    void CaptureOldTile(int layer_id, uint64_t key, TilePtr old_tile);
    void CaptureOldTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& tiles);
    // Como CaptureOldTiles, mas compartilha os ponteiros em vez de copiar cada tile (256 KB).
    // Contrato: os tiles já são snapshots privados que ninguém mais vai escrever (ex.: os que o
    // BrushEngine copia no primeiro toque do traço). Nunca passe tiles vivos do SparseGrid.
    void AdoptOldTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& snapshots);
    // F21h: o mesmo para o plano de umidade (Layer::WetGrid). Touch copia o ladrilho atual; Adopt
    // segue o contrato do AdoptOldTiles (snapshots privados do BrushEngine).
    void TouchWetTile(int layer_id, uint64_t key);
    void AdoptOldWetTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& snapshots);
    // F25: o mesmo para a máscara da camada (Layer::MaskGrid), quando o traço pinta nela. Segue o
    // contrato do AdoptOldTiles. Corpo em document_transaction_mask.cpp.
    void AdoptOldMaskTiles(int layer_id, const std::unordered_map<uint64_t, TilePtr>& snapshots);

    // Mutações vetoriais (camada Linework). Cada uma altera o modelo, re-rasteriza a área afetada
    // na hora e registra a mudança para undo/redo/rollback. Camada inexistente/não-Linework,
    // id desconhecido ou traço inválido: nada muda (kInvalidStrokeId / área vazia).
    LineworkStrokeId AddLineworkStroke(int layer_id, LineworkStroke stroke, RectI* out_dirty = nullptr);
    RectI RemoveLineworkStroke(int layer_id, LineworkStrokeId id);
    RectI ReplaceLineworkStroke(int layer_id, LineworkStrokeId id, LineworkStroke updated);

    void Commit();
    void Rollback();

    [[nodiscard]] bool IsCommitted() const noexcept { return committed_; }
    [[nodiscard]] bool IsRolledBack() const noexcept { return rolled_back_; }
    [[nodiscard]] const std::string& Description() const noexcept { return description_; }
    [[nodiscard]] size_t CapturedTileCount() const noexcept;
    [[nodiscard]] size_t EstimatedBytes() const noexcept;
    // Draw Coop: mudancas vetoriais ainda nao commitadas, por camada.
    [[nodiscard]] const std::map<int, LineworkChangeLog>& LineworkLogs() const noexcept {
        return linework_logs_;
    }
    // Draw Coop (C4): tiles capturados (layer_id -> (tile_key -> old_tile)).
    [[nodiscard]] const std::unordered_map<int, std::unordered_map<uint64_t, TilePtr>>&
    CapturedTiles() const noexcept {
        return captured_tiles_;
    }
    [[nodiscard]] const std::unordered_map<int, std::unordered_map<uint64_t, TilePtr>>&
    CapturedWetTiles() const noexcept {
        return captured_wet_tiles_;
    }

private:
    [[nodiscard]] Layer* LineworkLayer(int layer_id) noexcept;
    void CommitLineworkLogs();
    void RollbackLineworkLogs();
    void PushTileHistory(int layer_id);
    void CommitMaskOnlyLayers();   // F25: camadas em que só a máscara mudou
    void RollbackMaskTiles();

    Canvas& canvas_;
    HistoryManager& history_;
    std::string description_;
    DocumentTransaction* parent_ = nullptr;

    bool committed_ = false;
    bool rolled_back_ = false;

    // layer_id -> (tile_key -> old_tile snapshot)
    std::unordered_map<int, std::unordered_map<uint64_t, TilePtr>> captured_tiles_;
    // F21h: layer_id -> (tile_key -> ladrilho de umidade antigo). Vai no mesmo HistoryItem da cor.
    std::unordered_map<int, std::unordered_map<uint64_t, TilePtr>> captured_wet_tiles_;
    // F25: layer_id -> (tile_key -> ladrilho de máscara antigo).
    std::unordered_map<int, std::unordered_map<uint64_t, TilePtr>> captured_mask_tiles_;

    // layer_id -> mudanças vetoriais. Ordenado: commit/rollback em ordem determinística.
    // Diferente dos tiles, a filha NÃO repassa ao pai na hora: só no Commit (Append), para que um
    // rollback da filha não deixe mudanças desfeitas registradas no pai.
    std::map<int, LineworkChangeLog> linework_logs_;
};

} // namespace Draw
