#include "user_settings_input_io.hpp"
#include "state_crc32.hpp"
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace Draw {

namespace {

enum class ModifierContext : uint8_t {
    Global,      // vale com qualquer ferramenta
    Navigation,  // só junto com a tecla da mão
    Painting,
    Transform,
    Selection
};

ModifierContext ContextOf(ModifierFunction function) noexcept {
    switch (function) {
        case ModifierFunction::Pan:
        case ModifierFunction::TempEyedropper:
            return ModifierContext::Global;
        case ModifierFunction::DragZoom:
        case ModifierFunction::DragRotate:
            return ModifierContext::Navigation;
        case ModifierFunction::StraightLine:
            return ModifierContext::Painting;
        case ModifierFunction::TransformKeepAspect:
        case ModifierFunction::TransformDistort:
            return ModifierContext::Transform;
        case ModifierFunction::SelectionAdd:
        case ModifierFunction::SelectionSubtract:
            return ModifierContext::Selection;
    }
    return ModifierContext::Global;
}

bool FunctionsOverlap(ModifierFunction a, ModifierFunction b) noexcept {
    const ModifierContext ca = ContextOf(a);
    const ModifierContext cb = ContextOf(b);
    if (ca == ModifierContext::Navigation || cb == ModifierContext::Navigation) {
        const ModifierFunction other = (ca == ModifierContext::Navigation) ? b : a;
        return ContextOf(other) == ModifierContext::Navigation || other == ModifierFunction::Pan;
    }
    if (a == ModifierFunction::Pan || b == ModifierFunction::Pan) {
        return true;   // a mão vale em tudo, antes de tudo
    }
    // O conta-gotas temporário cede ao transformar e à seleção (a função da ferramenta vence, como
    // no Clip Studio); com o pincel ele disputaria a mesma tecla da reta.
    if (a == ModifierFunction::TempEyedropper || b == ModifierFunction::TempEyedropper) {
        const ModifierContext other = (a == ModifierFunction::TempEyedropper) ? cb : ca;
        return other == ModifierContext::Global || other == ModifierContext::Painting;
    }
    return ca == cb;
}

// v1 congelado. Folga nas tabelas para funções/botões novos sem trocar de versão: posição além da
// contagem atual é gravada 0 e ignorada na leitura. O CRC cobre tudo depois do magic/versão.
constexpr size_t kChunkModifierSlots = 16;
constexpr size_t kChunkPenSlots = 4;
constexpr size_t kChunkShortcutBytes = kPenShortcutKeyMax + 1;

struct InputChunkV1 {
    char magic[8]{};
    uint32_t version = kInputChunkVersion;   // 2 quando o trecho InputChunkTailV2 vem em seguida
    uint8_t modifiers[kChunkModifierSlots]{};
    uint8_t pen_actions[kChunkPenSlots]{};
    char pen_shortcuts[kChunkPenSlots][kChunkShortcutBytes]{};
    uint32_t crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<InputChunkV1>);
static_assert(kModifierFunctionCount <= kChunkModifierSlots);
static_assert(kPenButtonCount <= kChunkPenSlots);

constexpr size_t kCrcOffset = offsetof(InputChunkV1, modifiers);
constexpr size_t kCrcBytes = offsetof(InputChunkV1, crc32) - kCrcOffset;

uint32_t ChunkCrc(const InputChunkV1& chunk) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&chunk);
    return ~UpdateCrc32(bytes + kCrcOffset, kCrcBytes);
}

// v2 (F36c): o registro v1 inteiro (com a versão 2 no cabeçalho) seguido deste trecho. Quem só
// tem o v1 no disco lê os sentidos padrão do arraste.
constexpr uint32_t kInputChunkVersionTables = 1;
constexpr uint8_t kBrushDragDownGrowsSize = 1u << 0;
constexpr uint8_t kBrushDragLeftRaisesDensity = 1u << 1;
constexpr uint8_t kBrushDragKnownFlags = kBrushDragDownGrowsSize | kBrushDragLeftRaisesDensity;
// Opções gerais no byte que era reservado: o layout e a versão não mudam para quem já lê o v2.
constexpr uint8_t kInputOptionUseWinTab = 1u << 0;
// Bit ligado = fila DESLIGADA: arquivo antigo (bit zerado) fica com o padrão, que é ligada.
constexpr uint8_t kInputOptionNoStrokeQueue = 1u << 1;
constexpr uint8_t kInputOptionStrokeWorker = 1u << 2;
// Gravado por quem já conhece a ação ContextMenu. Sem ele, "Nenhum" no botão de baixo é o padrão antigo,
// gravado junto com outra opção qualquer, e vira o padrão novo.
constexpr uint8_t kInputOptionKnowsPenMenu = 1u << 3;

struct InputChunkTailV2 {
    uint8_t brush_drag_flags = 0;
    uint8_t options = 0;   // kInputOption* (bits desconhecidos são ignorados)
    uint8_t reserved[2]{};
    uint32_t crc32 = 0;   // só deste trecho
};

static_assert(std::is_trivially_copyable_v<InputChunkTailV2>);

uint32_t TailCrc(const InputChunkTailV2& tail) {
    return ComputeCrc32(&tail, offsetof(InputChunkTailV2, crc32));
}

size_t ChunkBytesOfVersion(uint32_t version) noexcept {
    if (version == kInputChunkVersionTables) {
        return sizeof(InputChunkV1);
    }
    if (version == kInputChunkVersion) {
        return sizeof(InputChunkV1) + sizeof(InputChunkTailV2);
    }
    return 0;
}

bool ReadInputTail(const uint8_t* data, InputSettings& out, bool& knows_pen_menu) {
    InputChunkTailV2 tail{};
    std::memcpy(&tail, data, sizeof(tail));
    if (tail.crc32 != TailCrc(tail) || (tail.brush_drag_flags & ~kBrushDragKnownFlags) != 0) {
        return false;
    }
    out.brush_drag.down_grows_size = (tail.brush_drag_flags & kBrushDragDownGrowsSize) != 0;
    out.brush_drag.left_raises_density = (tail.brush_drag_flags & kBrushDragLeftRaisesDensity) != 0;
    out.use_wintab = (tail.options & kInputOptionUseWinTab) != 0;
    out.stroke_queue = (tail.options & kInputOptionNoStrokeQueue) == 0;
    out.stroke_worker = (tail.options & kInputOptionStrokeWorker) != 0;
    knows_pen_menu = (tail.options & kInputOptionKnowsPenMenu) != 0;
    return true;
}

} // namespace

bool ModifierKeyAllowed(ModifierFunction function, ModifierKey key) noexcept {
    if (static_cast<size_t>(key) >= kModifierKeyCount) {
        return false;
    }
    if (key == ModifierKey::Space) {
        return function == ModifierFunction::Pan;
    }
    return true;
}

std::optional<ModifierFunction> FindModifierConflict(
    const InputSettings& settings, ModifierFunction function, ModifierKey key) noexcept {
    if (key == ModifierKey::None) {
        return std::nullopt;
    }
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        const auto other = static_cast<ModifierFunction>(i);
        if (other == function || settings.modifiers[i] != key) {
            continue;
        }
        if (FunctionsOverlap(function, other)) {
            return other;
        }
    }
    return std::nullopt;
}

bool IsValidInputSettings(const InputSettings& settings) noexcept {
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        const auto function = static_cast<ModifierFunction>(i);
        const ModifierKey key = settings.modifiers[i];
        if (!ModifierKeyAllowed(function, key) || FindModifierConflict(settings, function, key)) {
            return false;
        }
    }
    for (const PenButtonBinding& binding : settings.pen_buttons) {
        if (static_cast<size_t>(binding.action) >= kPenButtonActionCount ||
            binding.shortcut_key.size() > kPenShortcutKeyMax) {
            return false;
        }
    }
    return true;
}

void UserSettingsInputIO::Write(std::ostream& out, const InputSettings& settings) {
    InputSettings tables = settings;
    tables.pressure_curve = DefaultPressureCurve();   // F49: a curva tem anexo próprio
    const InputSettings defaults;
    if (tables == defaults || !IsValidInputSettings(settings)) {
        return;
    }
    InputChunkV1 chunk{};
    std::memcpy(chunk.magic, kInputChunkMagic, sizeof(kInputChunkMagic));
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        chunk.modifiers[i] = static_cast<uint8_t>(settings.modifiers[i]);
    }
    for (size_t i = 0; i < kPenButtonCount; ++i) {
        const PenButtonBinding& binding = settings.pen_buttons[i];
        chunk.pen_actions[i] = static_cast<uint8_t>(binding.action);
        std::memcpy(chunk.pen_shortcuts[i], binding.shortcut_key.data(), binding.shortcut_key.size());
    }
    chunk.crc32 = ChunkCrc(chunk);
    out.write(reinterpret_cast<const char*>(&chunk), sizeof(chunk));

    InputChunkTailV2 tail{};
    if (settings.brush_drag.down_grows_size) {
        tail.brush_drag_flags |= kBrushDragDownGrowsSize;
    }
    if (settings.brush_drag.left_raises_density) {
        tail.brush_drag_flags |= kBrushDragLeftRaisesDensity;
    }
    if (settings.use_wintab) {
        tail.options |= kInputOptionUseWinTab;
    }
    if (!settings.stroke_queue) {
        tail.options |= kInputOptionNoStrokeQueue;
    }
    if (settings.stroke_worker) {
        tail.options |= kInputOptionStrokeWorker;
    }
    tail.options |= kInputOptionKnowsPenMenu;
    tail.crc32 = TailCrc(tail);
    out.write(reinterpret_cast<const char*>(&tail), sizeof(tail));
}

size_t UserSettingsInputIO::ChunkBytes(const uint8_t* data, size_t size) noexcept {
    if (!data || size < sizeof(InputChunkV1) ||
        std::memcmp(data, kInputChunkMagic, sizeof(kInputChunkMagic)) != 0) {
        return 0;
    }
    InputChunkV1 header{};
    std::memcpy(&header, data, sizeof(header));
    const size_t bytes = ChunkBytesOfVersion(header.version);
    return bytes <= size ? bytes : 0;
}

bool UserSettingsInputIO::Read(const uint8_t* data, size_t size, InputSettings& out) {
    if (!data || size < sizeof(InputChunkV1)) {
        return false;
    }
    InputChunkV1 chunk{};
    std::memcpy(&chunk, data, sizeof(chunk));
    const size_t chunk_bytes = ChunkBytesOfVersion(chunk.version);
    if (std::memcmp(chunk.magic, kInputChunkMagic, sizeof(kInputChunkMagic)) != 0 ||
        chunk_bytes == 0 || size < chunk_bytes || chunk.crc32 != ChunkCrc(chunk)) {
        return false;
    }
    InputSettings settings;
    settings.pressure_curve = out.pressure_curve;   // F49: vem de outro anexo
    bool knows_pen_menu = false;
    if (chunk.version == kInputChunkVersion &&
        !ReadInputTail(data + sizeof(InputChunkV1), settings, knows_pen_menu)) {
        return false;
    }
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        if (chunk.modifiers[i] >= kModifierKeyCount) {
            return false;
        }
        settings.modifiers[i] = static_cast<ModifierKey>(chunk.modifiers[i]);
    }
    for (size_t i = 0; i < kPenButtonCount; ++i) {
        if (chunk.pen_actions[i] >= kPenButtonActionCount) {
            return false;
        }
        const char* text = chunk.pen_shortcuts[i];
        const size_t length = strnlen(text, kChunkShortcutBytes);
        if (length > kPenShortcutKeyMax) {
            return false;   // sem terminador dentro do campo
        }
        settings.pen_buttons[i] = PenButtonBinding{static_cast<PenButtonAction>(chunk.pen_actions[i]),
                                                   std::string(text, length)};
    }
    PenButtonBinding& lower = settings.pen_buttons[static_cast<size_t>(PenButton::Lower)];
    if (!knows_pen_menu && lower.action == PenButtonAction::None) {
        lower.action = PenButtonAction::ContextMenu;
    }
    if (!IsValidInputSettings(settings)) {
        return false;
    }
    out = settings;
    return true;
}

} // namespace Draw
