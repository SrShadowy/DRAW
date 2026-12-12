#pragma once

#include "canvas.hpp"
#include "linework_history.hpp"
#include <vector>
#include <memory>
#include <string>

namespace Draw {

enum class HistoryType {
    TileChange,
    AddLayer,
    RemoveLayer,
    MoveLayer,
    MergeDown,
    LayerProperty,
    CropCanvas,
    LineworkChange,  // traços de camada Linework: undo volta o modelo e re-rasteriza (não pixels)
    ResizeCanvas,    // F44: dimensões/DPI + grades, máscara, umidade e Linework
    SelectionChange  // seleção pura (retângulo/laço/varinha, inverter, selecionar tudo, desmarcar)
};

enum class LayerPropertyType {
    Opacity,
    BlendMode,
    Visibility,
    Clipping,
    LockTransparency,
    Locked,
    Name,
    LayerColorEnabled,
    LayerColorChange,
    Reference          // F23c: camada de referência do balde
};

struct LayerPropertyChangeData {
    LayerPropertyType prop = LayerPropertyType::Opacity;
    float old_opacity = 1.0f;
    float new_opacity = 1.0f;
    BlendMode old_blend = BlendMode::Normal;
    BlendMode new_blend = BlendMode::Normal;
    bool old_bool = false;
    bool new_bool = false;
    Color32 old_color;
    Color32 new_color;
    Color32 old_sub_color;
    Color32 new_sub_color;
    std::string old_name;
    std::string new_name;
};

struct CropCanvasData {
    int32_t old_width = 0;
    int32_t old_height = 0;
    int32_t new_width = 0;
    int32_t new_height = 0;
    // F44: o DPI também faz parte do estado restaurado (0 = não mexer).
    double old_dpi = 0;
    double new_dpi = 0;
    std::vector<std::pair<int, SparseGrid>> old_layer_grids;
    std::vector<std::pair<int, SparseGrid>> new_layer_grids;
    // F44: máscaras reamostradas no redimensionamento (o Crop não mexe nelas).
    std::vector<std::pair<int, SparseGrid>> old_mask_grids;
    std::vector<std::pair<int, SparseGrid>> new_mask_grids;
    // Modelos vetoriais por LayerId: o Crop traduz os nos, entao o undo precisa restaura-los
    // alem dos grids (I2). Camadas raster simplesmente nao entram nestas listas.
    std::vector<std::pair<int, LineworkModel>> old_linework;
    std::vector<std::pair<int, LineworkModel>> new_linework;
    // F21h: planos de umidade (só das camadas que tinham algum).
    std::vector<std::pair<int, SparseGrid>> old_wet_grids;
    std::vector<std::pair<int, SparseGrid>> new_wet_grids;

    [[nodiscard]] size_t Bytes() const noexcept {
        size_t bytes = sizeof(CropCanvasData);
        for (const auto& [id, grid] : old_layer_grids) {
            bytes += grid.ActiveTileCount() * Tile::BYTE_SIZE;
        }
        for (const auto& [id, grid] : new_layer_grids) {
            bytes += grid.ActiveTileCount() * Tile::BYTE_SIZE;
        }
        for (const auto* masks : {&old_mask_grids, &new_mask_grids}) {
            for (const auto& [id, grid] : *masks) {
                bytes += grid.ActiveTileCount() * Tile::BYTE_SIZE;
            }
        }
        for (const auto* wet : {&old_wet_grids, &new_wet_grids}) {
            for (const auto& [id, grid] : *wet) {
                bytes += grid.ActiveTileCount() * Tile::BYTE_SIZE;
            }
        }
        for (const auto& [id, model] : old_linework) {
            bytes += model.Bytes();
        }
        for (const auto& [id, model] : new_linework) {
            bytes += model.Bytes();
        }
        return bytes;
    }
};

struct HistoryItem {
    HistoryType type = HistoryType::TileChange;
    std::string description;

    int layer_id = 0;           // Identidade imutável da camada (Invariante I1)
    size_t original_index = 0;  // Posição para restauração estrutural
    size_t target_index = 0;

    LayerPtr layer_snapshot;
    LayerPtr second_layer_snapshot;

    std::vector<std::pair<uint64_t, TilePtr>> old_tiles;
    std::vector<std::pair<uint64_t, TilePtr>> new_tiles;
    // F21h: o mesmo para o plano de umidade (Layer::WetGrid), no mesmo passo do desfazer.
    std::vector<std::pair<uint64_t, TilePtr>> old_wet_tiles;
    std::vector<std::pair<uint64_t, TilePtr>> new_wet_tiles;

    LayerPropertyChangeData property_change;
    std::shared_ptr<CropCanvasData> crop_data;
    std::shared_ptr<LineworkChangeLog> linework_change;
    // Estado da seleção antes/depois. Fica no próprio item para que a mesma entrada que muda
    // pixels (mover, transformar, recortar, redimensionar) devolva também a seleção no undo.
    std::shared_ptr<Selection> selection_before;
    std::shared_ptr<Selection> selection_after;

    [[nodiscard]] size_t Bytes() const noexcept;
};

class HistoryManager {
public:
    explicit HistoryManager(size_t max_bytes = 512 * 1024 * 1024, size_t max_steps = 100)
        : max_bytes_(max_bytes), max_steps_(max_steps) {}
    ~HistoryManager() = default;

    void Push(HistoryItem item);
    [[nodiscard]] bool CanUndo() const noexcept { return !undo_stack_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !redo_stack_.empty(); }

    bool Undo(Canvas& canvas);
    bool Redo(Canvas& canvas);
    void Clear() noexcept;

    [[nodiscard]] size_t CurrentMemoryBytes() const noexcept { return current_bytes_; }
    [[nodiscard]] size_t MaxMemoryBytes() const noexcept { return max_bytes_; }
    [[nodiscard]] size_t MaxSteps() const noexcept { return max_steps_; }
    [[nodiscard]] size_t UndoSteps() const noexcept { return undo_stack_.size(); }
    void SetMaxMemoryBytes(size_t bytes) noexcept { max_bytes_ = bytes; }
    void SetMaxSteps(size_t steps) noexcept { max_steps_ = steps; }

    // Registradores diretos de mutações estruturais
    void RecordAddLayer(size_t index, LayerPtr layer);
    void RecordRemoveLayer(size_t index, LayerPtr layer);
    void RecordMoveLayer(int layer_id, size_t from_index, size_t to_index);
    void RecordMergeDown(int upper_layer_id, LayerPtr upper, LayerPtr lower_before);

    // Registradores de propriedades de camada
    void RecordOpacity(int layer_id, float old_op, float new_op);
    void RecordBlendMode(int layer_id, BlendMode old_b, BlendMode new_b);
    void RecordVisibility(int layer_id, bool old_v, bool new_v);
    void RecordClipping(int layer_id, bool old_c, bool new_c);
    void RecordLockAlpha(int layer_id, bool old_l, bool new_l);
    void RecordReference(int layer_id, bool old_r, bool new_r);
    void RecordRenameLayer(int layer_id, std::string old_name, std::string new_name);
    void RecordLayerColorEnabled(int layer_id, bool old_val, bool new_val);
    void RecordLayerColor(int layer_id, Color32 old_c, Color32 new_c, Color32 old_sub, Color32 new_sub);
    void RecordCrop(std::shared_ptr<CropCanvasData> crop_data);
    void RecordCanvasResize(std::shared_ptr<CropCanvasData> resize_data);
    // Seleção pura: um passo próprio. Sem mudança de estado, não empilha nada e devolve false.
    bool RecordSelection(Selection before, Selection after, std::string description);
    // Anexa a seleção ao último item (mover/transformar/recortar/redimensionar): o undo daquele
    // passo devolve pixels e seleção juntos. Sem mudança, deixa o item como está.
    void AttachSelectionToLast(Selection before, Selection after);

private:
    void PruneIfNeeded();

    size_t max_bytes_ = 512 * 1024 * 1024;
    size_t max_steps_ = 100;
    size_t current_bytes_ = 0;
    std::vector<HistoryItem> undo_stack_;
    std::vector<HistoryItem> redo_stack_;
};

} // namespace Draw
