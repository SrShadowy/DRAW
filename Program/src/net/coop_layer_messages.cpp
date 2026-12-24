// LAYER_TREE / LAYER_EDIT_REQUEST (F14/C3a, ficha 16 §5/§6c): codificacao com validacao estrita.
// Leitura SEQUENCIADA (uma chamada por instrucao): a ordem de avaliacao de argumentos nao e
// definida em C++ (ficha 16 §8).

#include "coop_layer_tree.hpp"
#include "coop_wire.hpp"

#include <cmath>

namespace Draw::Coop {

namespace {

constexpr uint8_t kMaxLayerType = static_cast<uint8_t>(LayerType::Folder);
constexpr uint8_t kMaxBlendMode = static_cast<uint8_t>(kLastBlendMode);

constexpr uint8_t kFlagVisible = 1u << 0;
constexpr uint8_t kFlagClipping = 1u << 1;
constexpr uint8_t kFlagLockAlpha = 1u << 2;
constexpr uint8_t kFlagLocked = 1u << 3;
constexpr uint8_t kFlagColorEnabled = 1u << 4;
constexpr uint8_t kFlagReference = 1u << 5;
constexpr uint8_t kFlagBorder = 1u << 6;
constexpr uint8_t kFlagIsolated = 1u << 7;

void WriteColor(Writer& w, Color32 c) {
    w.U8(c.r);
    w.U8(c.g);
    w.U8(c.b);
    w.U8(c.a);
}

Color32 ReadColor(Reader& r) {
    Color32 c;
    c.r = r.U8();
    c.g = r.U8();
    c.b = r.U8();
    c.a = r.U8();
    return c;
}

void WriteNode(Writer& w, const LayerNode& n) {
    w.I32(n.id);
    w.U8(static_cast<uint8_t>(n.type));
    w.I32(n.parent);
    w.Str(n.name);
    w.F64(static_cast<double>(n.opacity));
    w.U8(static_cast<uint8_t>(n.blend));
    uint8_t flags = 0;
    flags |= n.visible ? kFlagVisible : 0;
    flags |= n.clipping ? kFlagClipping : 0;
    flags |= n.lock_alpha ? kFlagLockAlpha : 0;
    flags |= n.locked ? kFlagLocked : 0;
    flags |= n.color_enabled ? kFlagColorEnabled : 0;
    flags |= n.reference ? kFlagReference : 0;
    flags |= n.border.Enabled() ? kFlagBorder : 0;
    flags |= n.isolated ? kFlagIsolated : 0;
    w.U8(flags);
    WriteColor(w, n.color);
    WriteColor(w, n.sub_color);
    w.U32(n.color_tag);
    WriteColor(w, n.border.Color());
    w.F64(n.border.WidthPx());
    w.F64(n.border.Hardness());
    w.F64(n.border.Opacity());
}

bool ReadNode(Reader& r, LayerNode& n) {
    n.id = r.I32();
    const uint8_t type = r.U8();
    n.parent = r.I32();
    n.name = r.Str(kMaxLayerNameBytes);
    const double opacity = r.F64();
    const uint8_t blend = r.U8();
    const uint8_t flags = r.U8();
    n.color = ReadColor(r);
    n.sub_color = ReadColor(r);
    n.color_tag = r.U32();
    const Color32 border_color = ReadColor(r);
    const double border_width = r.F64();
    const double border_hardness = r.F64();
    const double border_opacity = r.F64();
    n.border.SetColor(border_color);
    n.border.SetWidthPx(border_width);
    n.border.SetHardness(border_hardness);
    n.border.SetOpacity(border_opacity);
    n.border.SetEnabled((flags & kFlagBorder) != 0);
    n.type = static_cast<LayerType>(type);
    n.opacity = static_cast<float>(opacity);
    n.blend = static_cast<BlendMode>(blend);
    n.visible = (flags & kFlagVisible) != 0;
    n.clipping = (flags & kFlagClipping) != 0;
    n.lock_alpha = (flags & kFlagLockAlpha) != 0;
    n.locked = (flags & kFlagLocked) != 0;
    n.color_enabled = (flags & kFlagColorEnabled) != 0;
    n.reference = (flags & kFlagReference) != 0;
    n.isolated = (flags & kFlagIsolated) != 0;
    return type <= kMaxLayerType && blend <= kMaxBlendMode && std::isfinite(opacity) &&
           opacity >= 0.0 && opacity <= 1.0 &&
           n.border.WidthPx() >= kMinBorderWidthPx && n.border.WidthPx() <= kMaxBorderWidthPx &&
           n.border.Hardness() >= 0 && n.border.Hardness() <= 1 &&
           n.border.Opacity() >= 0 && n.border.Opacity() <= 1;
}

template <typename T>
std::optional<T> Finish(const Reader& r, T value, bool valid) {
    if (!valid || !r.Done()) {
        return std::nullopt;
    }
    return value;
}

} // namespace

Bytes Encode(const LayerTreeMsg& m) {
    Writer w;
    w.U64(m.seq);
    w.U32(static_cast<uint32_t>(m.nodes.size()));
    for (const LayerNode& n : m.nodes) {
        WriteNode(w, n);
    }
    return w.Take();
}

Bytes Encode(const LayerEditRequestMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U32(static_cast<uint32_t>(m.edits.size()));
    for (const LayerEdit& e : m.edits) {
        w.I32(e.id);
        w.U16(e.fields);
        w.I32(e.below_id);
        WriteNode(w, e.value);
    }
    return w.Take();
}

std::optional<LayerTreeMsg> DecodeLayerTree(const Bytes& p) {
    Reader r(p);
    LayerTreeMsg m;
    m.seq = r.U64();
    const uint32_t count = r.U32();
    bool valid = r.Ok() && count >= 1 && count <= kMaxTreeLayers;
    for (uint32_t i = 0; valid && i < count; ++i) {
        LayerNode n;
        valid = ReadNode(r, n) && r.Ok() && n.id > 0;
        m.nodes.push_back(std::move(n));
    }
    return Finish(r, std::move(m), valid);
}

std::optional<LayerEditRequestMsg> DecodeLayerEditRequest(const Bytes& p) {
    Reader r(p);
    LayerEditRequestMsg m;
    m.client_ref = r.U32();
    const uint32_t count = r.U32();
    bool valid = r.Ok() && count >= 1 && count <= kMaxTreeLayers;
    for (uint32_t i = 0; valid && i < count; ++i) {
        LayerEdit e;
        e.id = r.I32();
        e.fields = r.U16();
        e.below_id = r.I32();
        valid = ReadNode(r, e.value) && r.Ok() && e.id != 0 && (e.fields & ~kEditAllFields) == 0;
        m.edits.push_back(std::move(e));
    }
    return Finish(r, std::move(m), valid);
}

} // namespace Draw::Coop
