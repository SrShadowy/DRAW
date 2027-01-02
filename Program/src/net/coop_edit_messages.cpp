#include "coop_edit_messages.hpp"
#include "coop_brush_wire.hpp"
#include "coop_wire.hpp"

#include <cmath>

namespace Draw::Coop {

namespace {

constexpr uint8_t kMaxRoomMode = static_cast<uint8_t>(RoomMode::HostOnly);
constexpr uint8_t kMaxCommitKind = static_cast<uint8_t>(CommitKind::Redo);
constexpr uint8_t kMaxEncoding = static_cast<uint8_t>(TileEncoding::Zlib);
constexpr uint8_t kMaxPixelEncoding = static_cast<uint8_t>(TileEncoding::Superseded);   // só CommitTile
constexpr uint8_t kMaxRejected = static_cast<uint8_t>(RejectedReason::Conflict);
constexpr uint8_t kMaxLayerOp = static_cast<uint8_t>(LayerOpKind::Flatten);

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

template <typename T>
std::optional<T> Finish(const Reader& r, T value, bool valid = true) {
    if (!valid || !r.Done()) {
        return std::nullopt;
    }
    return value;
}

} // namespace

Bytes Encode(const RoomSettingsMsg& m) {
    Writer w;
    w.U8(static_cast<uint8_t>(m.mode));
    return w.Take();
}

Bytes Encode(const StrokeBeginMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.I32(m.layer_id);
    WriteParams(w, m.params);
    WriteColor(w, m.color);
    w.U64(m.custom_tip_hash);
    w.U16(m.author);
    w.U16(static_cast<uint16_t>(m.frame_hashes.size()));
    for (uint64_t hash : m.frame_hashes) {
        w.U64(hash);
    }
    w.U64(m.texture_hash);
    WriteStrokeCopies(w, m.copies);
    return w.Take();
}

Bytes Encode(const StrokePointsMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U16(static_cast<uint16_t>(m.points.size()));
    for (const StrokePoint& p : m.points) {
        w.F64(p.pos.x);
        w.F64(p.pos.y);
        w.F64(p.pressure);
        w.F64(p.tilt);
        w.F64(p.azimuth);
        w.F64(p.timestamp);
    }
    w.U16(m.author);
    return w.Take();
}

Bytes Encode(const StrokeEndMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U16(m.author);
    return w.Take();
}

Bytes Encode(const CustomTipDataMsg& m) {
    Writer w;
    w.U64(m.tip_hash);
    w.U16(m.width);
    w.U16(m.height);
    w.Str(m.name);
    w.U32(static_cast<uint32_t>(m.compressed_mask.size()));
    Bytes out = w.Take();
    out.insert(out.end(), m.compressed_mask.begin(), m.compressed_mask.end());
    return out;
}

Bytes Encode(const CommitMsg& m) {
    Writer w;
    w.U64(m.seq);
    w.U16(m.author);
    w.U32(m.client_ref);
    w.U8(static_cast<uint8_t>(m.kind));
    w.I32(m.layer_id);
    w.U32(m.tile_count);
    w.U32(m.wet_clock);
    w.U8(static_cast<uint8_t>(m.mask_state));
    w.I32(m.move.dx);
    w.I32(m.move.dy);
    w.U32(m.move_crc);
    return w.Take();
}

Bytes Encode(const CommitTileMsg& m) {
    Writer w;
    w.U64(m.seq);
    w.I32(m.layer_id);
    w.I32(m.tx);
    w.I32(m.ty);
    w.U32(m.version);
    w.U32(m.content_crc);
    w.U8(static_cast<uint8_t>(m.encoding));
    w.U32(static_cast<uint32_t>(m.data.size()));
    w.U8(static_cast<uint8_t>(m.wet_encoding));
    w.U32(static_cast<uint32_t>(m.wet_data.size()));
    Bytes out = w.Take();
    out.insert(out.end(), m.data.begin(), m.data.end());
    out.insert(out.end(), m.wet_data.begin(), m.wet_data.end());
    return out;
}

Bytes Encode(const RejectedMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U8(static_cast<uint8_t>(m.reason));
    w.Str(m.detail);
    return w.Take();
}

Bytes Encode(const LayerOpRequestMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U8(static_cast<uint8_t>(m.op));
    w.Str(m.name);
    w.I32(m.above_layer_id);
    w.U8(static_cast<uint8_t>(m.layer_type));
    return w.Take();
}

Bytes Encode(const LayerOpMsg& m) {
    Writer w;
    w.U64(m.seq);
    w.U16(m.author);
    w.U32(m.client_ref);
    w.U8(static_cast<uint8_t>(m.op));
    w.I32(m.layer_id);
    w.Str(m.name);
    w.I32(m.above_layer_id);
    w.U8(static_cast<uint8_t>(m.layer_type));
    return w.Take();
}

Bytes Encode(const LayerOwnerMsg& m) {
    Writer w;
    w.I32(m.layer_id);
    w.U16(m.owner);
    return w.Take();
}

Bytes Encode(const LayerOwnersMsg& m) {
    Writer w;
    w.U16(static_cast<uint16_t>(m.owners.size()));
    for (const LayerOwnerMsg& o : m.owners) {
        w.I32(o.layer_id);
        w.U16(o.owner);
    }
    return w.Take();
}

std::optional<RoomSettingsMsg> DecodeRoomSettings(const Bytes& p) {
    Reader r(p);
    const uint8_t mode = r.U8();
    return Finish(r, RoomSettingsMsg{static_cast<RoomMode>(mode)}, mode <= kMaxRoomMode);
}

std::optional<StrokeBeginMsg> DecodeStrokeBegin(const Bytes& p) {
    Reader r(p);
    StrokeBeginMsg m;
    m.client_ref = r.U32();
    m.layer_id = r.I32();
    const bool params_ok = ReadParams(r, m.params);
    m.color = ReadColor(r);
    m.custom_tip_hash = r.U64();
    m.author = r.U16();
    const uint16_t frames = r.U16();
    const bool frames_ok = r.Ok() && frames <= kMaxTipFrames;
    for (uint16_t i = 0; frames_ok && i < frames; ++i) {
        m.frame_hashes.push_back(r.U64());
    }
    m.texture_hash = r.U64();
    const bool copies_ok = ReadStrokeCopies(r, m.copies, kMaxCanvasCoord);
    return Finish(r, m, params_ok && frames_ok && copies_ok);
}

std::optional<StrokePointsMsg> DecodeStrokePoints(const Bytes& p) {
    Reader r(p);
    StrokePointsMsg m;
    m.client_ref = r.U32();
    const uint16_t count = r.U16();
    bool valid = r.Ok() && count <= kMaxPointsPerFrame;
    for (uint16_t i = 0; valid && i < count; ++i) {
        StrokePoint pt;
        pt.pos.x = r.F64();
        pt.pos.y = r.F64();
        pt.pressure = r.F64();
        pt.tilt = r.F64();
        pt.azimuth = r.F64();
        pt.timestamp = r.F64();
        valid = r.Ok() && FiniteWithin(pt.pos.x, kMaxCanvasCoord) &&
                FiniteWithin(pt.pos.y, kMaxCanvasCoord) && InUnit(pt.pressure) &&
                FiniteWithin(pt.tilt, kMaxAbsAngle) && FiniteWithin(pt.azimuth, kMaxAbsAngle) &&
                std::isfinite(pt.timestamp);
        m.points.push_back(pt);
    }
    m.author = r.U16();
    return Finish(r, m, valid);
}

std::optional<StrokeEndMsg> DecodeStrokeEnd(const Bytes& p) {
    Reader r(p);
    StrokeEndMsg m;
    m.client_ref = r.U32();
    m.author = r.U16();
    return Finish(r, m);
}

std::optional<CustomTipDataMsg> DecodeCustomTipData(const Bytes& p) {
    Reader r(p);
    CustomTipDataMsg m;
    m.tip_hash = r.U64();
    m.width = r.U16();
    m.height = r.U16();
    m.name = r.Str(kMaxResourceNameBytes);
    const uint32_t len = r.U32();
    if (!r.Ok() || m.tip_hash == 0 || m.width == 0 || m.height == 0 ||
        len == 0 || len != p.size() - r.Position()) {
        return std::nullopt;
    }
    m.compressed_mask.assign(p.begin() + static_cast<std::ptrdiff_t>(r.Position()), p.end());
    return m;
}

std::optional<CommitMsg> DecodeCommit(const Bytes& p) {
    Reader r(p);
    CommitMsg m;
    m.seq = r.U64();
    m.author = r.U16();
    m.client_ref = r.U32();
    const uint8_t kind = r.U8();
    m.layer_id = r.I32();
    m.tile_count = r.U32();
    m.wet_clock = r.U32();
    const uint8_t mask_state = r.U8();
    m.move.dx = r.I32();
    m.move.dy = r.I32();
    m.move_crc = r.U32();
    m.kind = static_cast<CommitKind>(kind);
    m.mask_state = static_cast<MaskState>(mask_state);
    const bool mask_ok = mask_state <= kMaxMaskState && (mask_state == 0 || IsMaskPlane(m.layer_id));
    const bool move_ok = !m.move.Any() || (m.move.Fits() && m.tile_count == 0 && mask_state == 0);
    return Finish(r, m, kind <= kMaxCommitKind && mask_ok && move_ok);
}

std::optional<CommitTileMsg> DecodeCommitTile(const Bytes& p) {
    Reader r(p);
    CommitTileMsg m;
    m.seq = r.U64();
    m.layer_id = r.I32();
    m.tx = r.I32();
    m.ty = r.I32();
    m.version = r.U32();
    m.content_crc = r.U32();
    const uint8_t enc = r.U8();
    const uint32_t len = r.U32();
    const uint8_t wet_enc = r.U8();
    const uint32_t wet_len = r.U32();
    if (!r.Ok() || enc > kMaxPixelEncoding || wet_enc > kMaxEncoding ||
        uint64_t{len} + wet_len != p.size() - r.Position()) {
        return std::nullopt;
    }
    m.encoding = static_cast<TileEncoding>(enc);
    m.wet_encoding = static_cast<TileEncoding>(wet_enc);
    const auto data_begin = p.begin() + static_cast<std::ptrdiff_t>(r.Position());
    m.data.assign(data_begin, data_begin + static_cast<std::ptrdiff_t>(len));
    m.wet_data.assign(data_begin + static_cast<std::ptrdiff_t>(len), p.end());
    const auto consistent_pair = [](TileEncoding e, const Bytes& d) {
        const bool has_pixels = e == TileEncoding::Zlib || e == TileEncoding::ZlibXor;
        return has_pixels != d.empty();
    };
    const bool consistent = consistent_pair(m.encoding, m.data) && consistent_pair(m.wet_encoding, m.wet_data);
    return consistent ? std::optional<CommitTileMsg>(std::move(m)) : std::nullopt;
}

std::optional<CommitTileAddress> PeekCommitTile(const Bytes& frame) {
    if (FrameTypeOf(frame) != MsgType::CommitTile) {
        return std::nullopt;
    }
    Reader r(frame.data() + kFrameHeaderBytes, frame.size() - kFrameHeaderBytes);
    CommitTileAddress a;
    a.seq = r.U64();
    a.layer_id = r.I32();
    a.tx = r.I32();
    a.ty = r.I32();
    a.version = r.U32();
    (void)r.U32();   // CRC do conteúdo
    a.encoding = static_cast<TileEncoding>(r.U8());
    return r.Ok() ? std::optional<CommitTileAddress>(a) : std::nullopt;
}

std::optional<int32_t> PeekCommitMove(const Bytes& frame) {
    if (FrameTypeOf(frame) != MsgType::Commit) {
        return std::nullopt;
    }
    const auto commit = DecodeCommit(Bytes(frame.begin() + kFrameHeaderBytes, frame.end()));
    return commit && commit->move.Any() ? std::optional<int32_t>(commit->layer_id) : std::nullopt;
}

std::optional<RejectedMsg> DecodeRejected(const Bytes& p) {
    Reader r(p);
    RejectedMsg m;
    m.client_ref = r.U32();
    const uint8_t reason = r.U8();
    m.detail = r.Str(kMaxReasonBytes);
    m.reason = static_cast<RejectedReason>(reason);
    return Finish(r, m, reason >= 1 && reason <= kMaxRejected);
}

std::optional<LayerOpRequestMsg> DecodeLayerOpRequest(const Bytes& p) {
    Reader r(p);
    LayerOpRequestMsg m;
    m.client_ref = r.U32();
    const uint8_t op = r.U8();
    m.name = r.Str(kMaxLayerNameBytes);
    m.above_layer_id = r.I32();
    const uint8_t type = r.U8();
    m.op = static_cast<LayerOpKind>(op);
    m.layer_type = static_cast<LayerType>(type);
    return Finish(r, m, op >= 1 && op <= kMaxLayerOp &&
                        type <= static_cast<uint8_t>(LayerType::Folder) &&
                        type != static_cast<uint8_t>(LayerType::Folder));
}

std::optional<LayerOpMsg> DecodeLayerOp(const Bytes& p) {
    Reader r(p);
    LayerOpMsg m;
    m.seq = r.U64();
    m.author = r.U16();
    m.client_ref = r.U32();
    const uint8_t op = r.U8();
    m.layer_id = r.I32();
    m.name = r.Str(kMaxLayerNameBytes);
    m.above_layer_id = r.I32();
    const uint8_t type = r.U8();
    m.op = static_cast<LayerOpKind>(op);
    m.layer_type = static_cast<LayerType>(type);
    return Finish(r, m, op >= 1 && op <= kMaxLayerOp && m.layer_id >= 0 && !IsMaskPlane(m.layer_id) &&
                        type <= static_cast<uint8_t>(LayerType::Folder) &&
                        type != static_cast<uint8_t>(LayerType::Folder));
}

std::optional<LayerOwnerMsg> DecodeLayerOwner(const Bytes& p) {
    Reader r(p);
    LayerOwnerMsg m;
    m.layer_id = r.I32();
    m.owner = r.U16();
    return Finish(r, m, m.layer_id >= 0);
}

std::optional<LayerOwnersMsg> DecodeLayerOwners(const Bytes& p) {
    Reader r(p);
    LayerOwnersMsg m;
    const uint16_t count = r.U16();
    bool valid = r.Ok() && count <= kMaxOwnedLayers;
    for (uint16_t i = 0; valid && i < count; ++i) {
        LayerOwnerMsg o;
        o.layer_id = r.I32();
        o.owner = r.U16();
        valid = r.Ok() && o.layer_id >= 0;
        m.owners.push_back(o);
    }
    return Finish(r, m, valid);
}

} // namespace Draw::Coop
