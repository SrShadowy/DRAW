#pragma once

// Estrutura de camadas e pastas do Draw Coop (F14/C3a, ficha 16 §6c). C++ puro, sem Qt.
// O Host difunde o ESTADO completo (LAYER_TREE); o convidado manda a DIFERENCA do que fez na UI
// (LAYER_EDIT_REQUEST), validada pelas mesmas regras dos dois lados.

#include "coop_edit_messages.hpp"

#include "../core/canvas/canvas.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Draw::Coop {

inline constexpr size_t kMaxTreeLayers = kMaxOwnedLayers;
inline constexpr int32_t kRootFolderId = 0;

// O que todos compartilham de uma camada. Sem `collapsed` (local, §6c) e sem pixels.
struct LayerNode {
    int32_t id = 0;
    LayerType type = LayerType::Raster;
    int32_t parent = kRootFolderId;
    std::string name;
    float opacity = 1.0f;
    BlendMode blend = BlendMode::Normal;
    bool isolated = false;         // pasta isolada; muda junto do modo (kEditBlend)
    bool visible = true;
    bool clipping = false;
    bool lock_alpha = false;
    bool locked = false;
    bool color_enabled = false;
    bool reference = false;        // F23c: camada de referência do balde
    Color32 color;
    Color32 sub_color;
    uint32_t color_tag = 0;
    BorderEffect border;   // contorno de grupo (vem com o estado da camada no LAYER_TREE)

    bool operator==(const LayerNode&) const = default;
};

using LayerTree = std::vector<LayerNode>;   // de baixo para cima (indice 0 = fundo)

struct LayerTreeMsg {
    uint64_t seq = 0;
    LayerTree nodes;
};

// Campos de uma mudanca (bits). Os valores vao em LayerEdit::value.
enum LayerEditField : uint16_t {
    kEditPlace = 1u << 0,          // reposiciona: logo acima de `below_id`
    kEditParent = 1u << 1,
    kEditName = 1u << 2,
    kEditOpacity = 1u << 3,
    kEditBlend = 1u << 4,
    kEditVisible = 1u << 5,
    kEditClipping = 1u << 6,
    kEditLockAlpha = 1u << 7,
    kEditLocked = 1u << 8,
    kEditColor = 1u << 9,          // liga/desliga + cor principal + sub
    kEditColorTag = 1u << 10,
    kEditRemove = 1u << 11,
    kEditNewFolder = 1u << 12,     // id < 0 e provisorio; o Host aloca o definitivo
    kEditReference = 1u << 13,     // F23c
    kEditBorder = 1u << 14,        // contorno de grupo (cor, largura, dureza e opacidade)
};
inline constexpr uint16_t kEditAllFields = (1u << 15) - 1;
inline constexpr uint16_t kEditStructure = kEditPlace | kEditParent;

struct LayerEdit {
    int32_t id = 0;                // < 0: pasta nova deste pedido
    uint16_t fields = 0;
    int32_t below_id = kRootFolderId;   // kEditPlace: vizinha de baixo na ordem desejada (0 = fundo)
    LayerNode value;               // value.parent pode ser id provisorio (< 0)
};

struct LayerEditRequestMsg {
    uint32_t client_ref = 0;
    std::vector<LayerEdit> edits;
};

[[nodiscard]] Bytes Encode(const LayerTreeMsg& m);
[[nodiscard]] Bytes Encode(const LayerEditRequestMsg& m);
[[nodiscard]] std::optional<LayerTreeMsg> DecodeLayerTree(const Bytes& p);
[[nodiscard]] std::optional<LayerEditRequestMsg> DecodeLayerEditRequest(const Bytes& p);

[[nodiscard]] LayerNode CaptureNode(const Layer& layer);
[[nodiscard]] LayerTree CaptureTree(const Canvas& canvas);

// Ajusta o canvas a arvore oficial: remove o que sobra, cria o que falta (ou troca se o tipo
// mudou), reordena e atualiza propriedades. Preserva `collapsed` e a camada ativa (por id).
// false (canvas intocado) se a arvore for incoerente. `changed` = algo foi alterado.
bool ApplyTree(Canvas& canvas, const LayerTree& tree, bool* changed = nullptr);

// Quem pode editar a camada `id` (regras §6b do participante que pede).
using CanEditFn = std::function<bool(int32_t layer_id)>;

// Diferenca minima de `before` para `after` (o que a UI do convidado fez).
[[nodiscard]] LayerEditRequestMsg DiffTree(const LayerTree& before, const LayerTree& after,
                                           const CanEditFn& can_edit);

// Regras §6b/§6c sobre o estado ATUAL do canvas. nullopt = aceito. `can_create` = pode criar pasta.
[[nodiscard]] std::optional<RejectedReason> ValidateLayerEdits(const Canvas& canvas,
                                                               const LayerEditRequestMsg& request,
                                                               const CanEditFn& can_edit, bool can_create);

// Aplica um pedido JA VALIDADO. `allocate_id` da o id definitivo de cada pasta nova; devolve os ids
// criados (para os donos).
std::vector<int32_t> ApplyLayerEdits(Canvas& canvas, const LayerEditRequestMsg& request,
                                     const std::function<int32_t()>& allocate_id);

} // namespace Draw::Coop
