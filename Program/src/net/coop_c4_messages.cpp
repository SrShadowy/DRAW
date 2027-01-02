#include "coop_c4_messages.hpp"
#include "coop_wire.hpp"

#include <algorithm>

namespace Draw::Coop {

namespace {

constexpr uint8_t kMaxEncoding = static_cast<uint8_t>(TileEncoding::ZlibXor);

// As duas pontas juntas ou nenhuma, e só na máscara.
bool ReadMaskChange(Reader& r, int32_t plane, MaskChange& change) {
    const uint8_t before = r.U8();
    const uint8_t after = r.U8();
    if (!r.Ok() || before > kMaxMaskState || after > kMaxMaskState || (before == 0) != (after == 0)) {
        return false;
    }
    change = {static_cast<MaskState>(before), static_cast<MaskState>(after)};
    return !change.Any() || (before != after && IsMaskPlane(plane));
}

} // namespace

Bytes Encode(const DeltaSubmitMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.I32(m.layer_id);
    w.U8(m.more ? 1 : 0);
    w.U8(static_cast<uint8_t>(m.mask.before));
    w.U8(static_cast<uint8_t>(m.mask.after));
    w.U32(static_cast<uint32_t>(m.tiles.size()));
    Bytes out = w.Take();
    for (const DeltaTileEntry& tile : m.tiles) {
        Writer tw;
        tw.I32(tile.tx);
        tw.I32(tile.ty);
        tw.U32(tile.base_version);
        tw.U8(static_cast<uint8_t>(tile.encoding));
        tw.U32(tile.content_crc);
        tw.U32(static_cast<uint32_t>(tile.data.size()));
        const Bytes hdr = tw.Take();
        out.insert(out.end(), hdr.begin(), hdr.end());
        out.insert(out.end(), tile.data.begin(), tile.data.end());
    }
    return out;
}

Bytes Encode(const MoveSubmitMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.I32(m.move.dx);
    w.I32(m.move.dy);
    w.U16(static_cast<uint16_t>(m.planes.size()));
    for (const int32_t plane : m.planes) {
        w.I32(plane);
    }
    return w.Take();
}

std::optional<MoveSubmitMsg> DecodeMoveSubmit(const Bytes& p) {
    Reader r(p);
    MoveSubmitMsg m;
    m.client_ref = r.U32();
    m.move.dx = r.I32();
    m.move.dy = r.I32();
    const uint16_t count = r.U16();
    if (!r.Ok() || m.client_ref == 0 || !m.move.Any() || !m.move.Fits() || count == 0 || count > kMaxMovePlanes) {
        return std::nullopt;
    }
    for (uint16_t i = 0; r.Ok() && i < count; ++i) {
        m.planes.push_back(r.I32());
    }
    std::vector<int32_t> sorted = m.planes;
    std::sort(sorted.begin(), sorted.end());
    const bool repeated = std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end();
    if (!r.Done() || repeated) {   // repetido: poucos bytes custariam milhares de deslocamentos ao anfitrião
        return std::nullopt;
    }
    return m;
}

Bytes Encode(const TileVersionsMsg& m) {
    Writer w;
    w.U32(static_cast<uint32_t>(m.entries.size()));
    for (const TileVersionEntry& e : m.entries) {
        w.I32(e.layer_id);
        w.I32(e.tx);
        w.I32(e.ty);
        w.U32(e.version);
    }
    return w.Take();
}

std::optional<TileVersionsMsg> DecodeTileVersions(const Bytes& p) {
    Reader r(p);
    const uint32_t count = r.U32();
    if (!r.Ok() || count > kMaxDeltaTilesPerMsg) {
        return std::nullopt;
    }
    TileVersionsMsg m;
    m.entries.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        TileVersionEntry e;
        e.layer_id = r.I32();
        e.tx = r.I32();
        e.ty = r.I32();
        e.version = r.U32();
        if (!r.Ok() || e.layer_id < 0) {
            return std::nullopt;
        }
        m.entries.push_back(e);
    }
    return m;
}

Bytes Encode(const UndoRequestMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U64(m.target_seq);
    return w.Take();
}
Bytes Encode(const RedoRequestMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.U64(m.target_seq);
    return w.Take();
}

Bytes Encode(const LayerChecksumMsg& m) {
    Writer w;
    w.I32(m.layer_id);
    w.U32(m.crc32);
    return w.Take();
}

Bytes Encode(const ResyncRequestMsg& m) {
    Writer w;
    w.I32(m.layer_id);
    w.U16(static_cast<uint16_t>(m.tiles.size()));
    for (const auto& [tx, ty] : m.tiles) {
        w.I32(tx);
        w.I32(ty);
    }
    return w.Take();
}

std::optional<DeltaSubmitMsg> DecodeDeltaSubmit(const Bytes& p) {
    Reader r(p);
    DeltaSubmitMsg m;
    m.client_ref = r.U32();
    m.layer_id = r.I32();
    const uint8_t more = r.U8();
    m.more = (more == 1);
    const bool mask_ok = ReadMaskChange(r, m.layer_id, m.mask);
    const uint32_t count = r.U32();
    if (!r.Ok() || more > 1 || !mask_ok || m.client_ref == 0 || m.layer_id < 0 ||
        (count == 0 && !m.mask.Any()) || count > kMaxDeltaTilesPerMsg) {
        return std::nullopt;
    }
    m.tiles.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        DeltaTileEntry entry;
        entry.tx = r.I32();
        entry.ty = r.I32();
        entry.base_version = r.U32();
        const uint8_t enc = r.U8();
        entry.content_crc = r.U32();
        const uint32_t data_len = r.U32();
        if (!r.Ok() || enc > kMaxEncoding || data_len > kMaxFramePayload) {
            return std::nullopt;
        }
        entry.encoding = static_cast<TileEncoding>(enc);
        if (entry.encoding == TileEncoding::Empty && data_len != 0) {
            return std::nullopt;
        }
        if (entry.encoding != TileEncoding::Empty && data_len == 0) {
            return std::nullopt;
        }
        entry.data.reserve(data_len);
        for (uint32_t j = 0; j < data_len; ++j) {
            entry.data.push_back(r.U8());
            if (!r.Ok()) {
                return std::nullopt;
            }
        }
        m.tiles.push_back(std::move(entry));
    }
    if (!r.Done()) {
        return std::nullopt;
    }
    return m;
}

std::optional<UndoRequestMsg> DecodeUndoRequest(const Bytes& p) {
    Reader r(p);
    UndoRequestMsg m;
    m.client_ref = r.U32();
    m.target_seq = r.U64();
    if (!r.Done() || m.client_ref == 0 || m.target_seq == 0) {
        return std::nullopt;
    }
    return m;
}
std::optional<RedoRequestMsg> DecodeRedoRequest(const Bytes& p) {
    Reader r(p);
    RedoRequestMsg m;
    m.client_ref = r.U32();
    m.target_seq = r.U64();
    if (!r.Done() || m.client_ref == 0 || m.target_seq == 0) {
        return std::nullopt;
    }
    return m;
}

std::optional<LayerChecksumMsg> DecodeLayerChecksum(const Bytes& p) {
    Reader r(p);
    LayerChecksumMsg m;
    m.layer_id = r.I32();
    m.crc32 = r.U32();
    if (!r.Done() || m.layer_id < 0) {
        return std::nullopt;
    }
    return m;
}

std::optional<ResyncRequestMsg> DecodeResyncRequest(const Bytes& p) {
    Reader r(p);
    ResyncRequestMsg m;
    m.layer_id = r.I32();
    const uint16_t count = r.U16();
    if (!r.Ok() || m.layer_id < 0 || count > kMaxDeltaTilesPerMsg) {
        return std::nullopt;
    }
    for (uint16_t i = 0; r.Ok() && i < count; ++i) {
        const int32_t tx = r.I32();
        m.tiles.emplace_back(tx, r.I32());
    }
    if (!r.Done()) {
        return std::nullopt;
    }
    return m;
}

} // namespace Draw::Coop
