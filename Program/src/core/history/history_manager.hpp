#pragma once

#include "../canvas/canvas.hpp"
#include "../linework/linework_history.hpp"
#include "../base/ui_text_mark.hpp"
#include "../layers/layer_arrangement.hpp"
#include <chrono>
#include <vector>
#include <functional>
#include <memory>
#include <optional>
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
    SelectionChange, // seleção pura (retângulo/laço/varinha, inverter, selecionar tudo, desmarcar)
    Compound         // F39: um gesto que mexe em várias camadas; desfaz e refaz as partes juntas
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
    Reference,         // F23c: camada de referência do balde
    Border             // contorno de grupo (todas as configurações num passo)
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
    BorderEffect old_border;
    BorderEffect new_border;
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
    // Quanto o desenho andou, ou o giro/espelho dele: as linhas-guia da vista (F41h) seguem o desfazer.
    int32_t shift_x = 0;
    int32_t shift_y = 0;
    std::optional<CanvasOrientation> turn;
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

    // Ladrilhos divididos (ShareTiles) entre os lados antes/depois contam uma vez: crescer sem
    // deslocar guarda os mesmos ladrilhos dos dois lados. A divisão com a camada viva continua
    // contada (conservador: depois que a camada pinta, só o histórico segura o ladrilho antigo).
    [[nodiscard]] size_t Bytes() const noexcept;
};

// Pausa máxima entre dois toques de seta para continuarem o mesmo passo de desfazer. Maior que a
// espera do sistema até a tecla segurada começar a repetir (até 660 ms em alguns ambientes).
inline constexpr std::chrono::milliseconds kOpenStepWindow{1000};

struct HistoryItem {
    HistoryType type = HistoryType::TileChange;
    std::string description;

    int layer_id = 0;           // Identidade imutável da camada (Invariante I1)
    size_t original_index = 0;  // Posição para restauração estrutural
    LayerArrangement old_places;   // MoveLayer: a pilha inteira, com a pasta de cada camada
    LayerArrangement new_places;

    LayerPtr layer_snapshot;
    LayerPtr second_layer_snapshot;

    std::vector<std::pair<uint64_t, TilePtr>> old_tiles;
    std::vector<std::pair<uint64_t, TilePtr>> new_tiles;
    // F21h: o mesmo para o plano de umidade (Layer::WetGrid), no mesmo passo do desfazer.
    std::vector<std::pair<uint64_t, TilePtr>> old_wet_tiles;
    std::vector<std::pair<uint64_t, TilePtr>> new_wet_tiles;

    // F25: a máscara da camada no mesmo passo (traço na máscara, mover, criar/excluir/aplicar).
    std::vector<std::pair<uint64_t, TilePtr>> old_mask_tiles;
    std::vector<std::pair<uint64_t, TilePtr>> new_mask_tiles;
    // Só quando o passo liga ou desliga a máscara (criar, excluir, aplicar).
    struct MaskToggle {
        bool before = false;
        bool after = false;
    };
    std::optional<MaskToggle> mask_toggle;
    std::optional<MaskToggle> mask_active;   // só quando o passo ativa ou desativa a máscara

    LayerPropertyChangeData property_change;
    std::shared_ptr<CropCanvasData> crop_data;
    std::shared_ptr<LineworkChangeLog> linework_change;
    // Estado da seleção antes/depois. Fica no próprio item para que a mesma entrada que muda
    // pixels (mover, transformar, recortar, redimensionar) devolva também a seleção no undo.
    std::shared_ptr<Selection> selection_before;
    std::shared_ptr<Selection> selection_after;

    // F39 (HistoryType::Compound): os passos que formam o gesto, na ordem em que foram feitos. O
    // desfazer os aplica de trás para a frente. A seleção do gesto fica no item de fora.
    std::shared_ptr<std::vector<HistoryItem>> parts;

    // F36a: até quando o próximo toque de seta pode continuar este passo. Vazio = passo fechado.
    std::optional<std::chrono::steady_clock::time_point> open_until;

    [[nodiscard]] size_t Bytes() const noexcept;
};

class HistoryManager {
public:
    explicit HistoryManager(size_t max_bytes = 512 * 1024 * 1024, size_t max_steps = 100)
        : max_bytes_(max_bytes), max_steps_(max_steps) {}
    ~HistoryManager() = default;

    void Push(HistoryItem item);
    // F39: várias partes como UM passo de desfazer. Sem partes não empilha nada; com uma só, ela
    // entra como item comum (o gesto numa camada continua igual ao de sempre).
    void PushCompound(std::string description, std::vector<HistoryItem> parts);
    // Entre BeginBatch e EndBatch, Push e PushCompound juntam os itens em vez de empilhar; EndBatch
    // os empilha como um passo só (PushCompound). Aninhado, só o par de fora empilha.
    void BeginBatch() noexcept;
    void EndBatch(std::string description);

    // F36a: o último passo, se ainda aceita continuação (nullptr = o próximo é um passo novo). Quem
    // continua confere se nada mudou desde ele, tira-o com TakeOpenLast e empilha um no lugar, com o
    // "antes" do que saiu.
    [[nodiscard]] const HistoryItem* OpenLast() const noexcept;
    [[nodiscard]] std::optional<HistoryItem> TakeOpenLast();
    void KeepLastOpen();
    [[nodiscard]] bool CanUndo() const noexcept { return !undo_stack_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !redo_stack_.empty(); }

    bool Undo(Canvas& canvas);
    bool Redo(Canvas& canvas);
    void Clear() noexcept;

    // F22: aviso de quem mantém uma sessão aberta sobre o documento (o liquify mostra a prévia nas
    // próprias camadas). Dispara UMA vez, antes de o próximo passo entrar na pilha e antes de
    // qualquer desfazer ou refazer, para a sessão gravar o passo dela primeiro e a pilha continuar
    // na ordem do que aconteceu. Quem ainda precisar se registra de novo. Vazio = sem aviso.
    void SetBeforeChangeHook(std::function<void()> hook) { before_change_ = std::move(hook); }
    [[nodiscard]] bool HasBeforeChangeHook() const noexcept { return static_cast<bool>(before_change_); }

    [[nodiscard]] size_t CurrentMemoryBytes() const noexcept { return current_bytes_; }
    [[nodiscard]] size_t MaxMemoryBytes() const noexcept { return max_bytes_; }
    [[nodiscard]] size_t MaxSteps() const noexcept { return max_steps_; }
    [[nodiscard]] size_t UndoSteps() const noexcept { return undo_stack_.size(); }
    // Para o painel de histórico, só leitura. UndoItems: do passo mais antigo ao mais novo.
    // RedoItems: o último é o próximo a refazer.
    [[nodiscard]] const std::vector<HistoryItem>& UndoItems() const noexcept { return undo_stack_; }
    [[nodiscard]] const std::vector<HistoryItem>& RedoItems() const noexcept { return redo_stack_; }
    // Passos antigos já saíram pelo limite (passos ou memória): desfazer tudo não volta ao começo.
    [[nodiscard]] bool DroppedOldSteps() const noexcept { return dropped_old_steps_; }
    void SetMaxMemoryBytes(size_t bytes) noexcept { max_bytes_ = bytes; }
    // Falta memória: larga o que havia para refazer e os passos mais antigos, até caber em
    // `keep_bytes`. O último passo fica sempre.
    void ReleaseMemory(size_t keep_bytes);
    void SetMaxSteps(size_t steps) noexcept { max_steps_ = steps; }

    // Registradores diretos de mutações estruturais
    void RecordAddLayer(size_t index, LayerPtr layer);
    void RecordRemoveLayer(size_t index, LayerPtr layer);
    // `before` é a pilha antes do gesto; a de agora é a do canvas. Igual = não empilha nada.
    void RecordMoveLayer(const Canvas& canvas, int layer_id, LayerArrangement before);
    void RecordMergeDown(LayerPtr upper, LayerPtr lower_before);

    // Registradores de propriedades de camada
    void RecordOpacity(int layer_id, float old_op, float new_op);
    // A pasta isolada muda no mesmo passo do modo dela (numa camada, os dois últimos ficam falsos).
    void RecordBlendMode(int layer_id, BlendMode old_b, BlendMode new_b, bool old_isolated = false,
                         bool new_isolated = false);
    void RecordVisibility(int layer_id, bool old_v, bool new_v);
    void RecordClipping(int layer_id, bool old_c, bool new_c);
    void RecordLockAlpha(int layer_id, bool old_l, bool new_l);
    void RecordLocked(int layer_id, bool old_l, bool new_l);
    void RecordReference(int layer_id, bool old_r, bool new_r);
    void RecordRenameLayer(int layer_id, std::string old_name, std::string new_name);
    void RecordLayerColorEnabled(int layer_id, bool old_val, bool new_val);
    void RecordLayerColor(int layer_id, Color32 old_c, Color32 new_c, Color32 old_sub, Color32 new_sub);
    void RecordBorder(int layer_id, const BorderEffect& old_border, const BorderEffect& new_border);
    void RecordCrop(std::shared_ptr<CropCanvasData> crop_data);
    // Também serve ao giro/espelho do documento (F51): o mesmo retrato antes/depois, outro nome.
    void RecordCanvasResize(std::shared_ptr<CropCanvasData> resize_data,
                            std::string description = DRAW_UI_TEXT("Draw::UiText", "Redimensionar Canvas"));
    // Seleção pura: um passo próprio. Sem mudança de estado, não empilha nada e devolve false.
    bool RecordSelection(Selection before, Selection after, std::string description);
    // Anexa a seleção ao último item (mover/transformar/recortar/redimensionar): o undo daquele
    // passo devolve pixels e seleção juntos. Sem mudança, deixa o item como está.
    void AttachSelectionToLast(Selection before, Selection after);

private:
    void PruneIfNeeded(size_t max_bytes);
    void DropRedo();
    void NotifyBeforeChange();
    std::function<void()> before_change_;

    size_t max_bytes_ = 512 * 1024 * 1024;
    size_t max_steps_ = 100;
    size_t current_bytes_ = 0;
    bool dropped_old_steps_ = false;
    std::vector<HistoryItem> undo_stack_;
    std::vector<HistoryItem> redo_stack_;
    // F39: itens juntados entre BeginBatch e EndBatch, e quantos BeginBatch estão abertos.
    std::vector<HistoryItem> batch_;
    int batch_depth_ = 0;
};

} // namespace Draw
