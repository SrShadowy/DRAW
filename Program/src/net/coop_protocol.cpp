#include "coop_protocol.hpp"
#include "coop_wire.hpp"

#include <cmath>
#include <cstring>

namespace Draw::Coop {

namespace {

constexpr uint8_t kFirstPrintable = 0x20;
constexpr uint8_t kDeleteChar = 0x7F;
// Quanto do buffer ja consumido tolerar antes de compactar (evita realocar a cada quadro).
constexpr size_t kCompactThreshold = 64u * 1024u;

void WritePeer(Writer& w, const PeerInfo& p) {
    w.U16(p.peer_id);
    w.Str(p.nick);
    w.U32(p.color_rgba);
    w.U8(static_cast<uint8_t>(p.role));
}

PeerInfo ReadPeer(Reader& r, bool& valid) {
    PeerInfo p;
    p.peer_id = r.U16();
    p.nick = r.Str(kMaxNickBytes);
    p.color_rgba = r.U32();
    const uint8_t role = r.U8();
    valid = valid && r.Ok() && IsValidNick(p.nick) &&
            role <= static_cast<uint8_t>(PeerRole::Spectator);
    p.role = static_cast<PeerRole>(role);
    return p;
}

template <typename T>
std::optional<T> Finish(const Reader& r, T value, bool valid = true) {
    if (!valid || !r.Done()) {
        return std::nullopt;
    }
    return value;
}

} // namespace

bool IsValidNick(const std::string& nick) noexcept {
    if (nick.empty() || nick.size() > kMaxNickBytes) {
        return false;
    }
    for (unsigned char c : nick) {
        if (c < kFirstPrintable || c == kDeleteChar) {
            return false;
        }
    }
    return true;
}

MsgType FrameTypeOf(const Bytes& frame) noexcept {
    if (frame.size() < kFrameHeaderBytes) {
        return MsgType{};
    }
    Reader r(frame.data(), kFrameHeaderBytes);
    (void)r.U32();   // magic
    (void)r.U16();   // versão
    return static_cast<MsgType>(r.U16());
}

Bytes EncodeFrame(MsgType type, const Bytes& payload) {
    Writer w;
    w.U32(kFrameMagic);
    w.U16(kProtocolVersion);
    w.U16(static_cast<uint16_t>(type));
    w.U32(static_cast<uint32_t>(payload.size()));
    Bytes frame = w.Take();
    frame.insert(frame.end(), payload.begin(), payload.end());
    return frame;
}

void FrameDecoder::Compact() noexcept {
    if (read_pos_ == 0) {
        return;
    }
    if (read_pos_ < buffer_.size()) {
        // Ainda ha quadro pela frente: compacta só de vez em quando, para nao realocar a cada um.
        if (read_pos_ >= kCompactThreshold) {
            buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(read_pos_));
            read_pos_ = 0;
        }
        return;
    }
    // Tudo consumido: libera de verdade se o buffer cresceu (ex.: snapshot de 1 MiB).
    if (buffer_.capacity() > kCompactThreshold) {
        Bytes().swap(buffer_);
    } else {
        buffer_.clear();
    }
    read_pos_ = 0;
}

void FrameDecoder::Feed(const uint8_t* data, size_t size) {
    if (error_ || size == 0) {
        return;
    }
    Compact();
    buffer_.insert(buffer_.end(), data, data + size);
}

FrameDecoder::Result FrameDecoder::Next(Frame& out) {
    if (error_) {
        return Result::Error;
    }
    const size_t available = buffer_.size() - read_pos_;
    if (available < kFrameHeaderBytes) {
        return Result::NeedMore;
    }
    Reader r(buffer_.data() + read_pos_, kFrameHeaderBytes);
    const uint32_t magic = r.U32();
    const uint16_t version = r.U16();
    const uint16_t type = r.U16();
    const uint32_t payload_len = r.U32();
    if (magic != kFrameMagic || version != kProtocolVersion || payload_len > kMaxFramePayload) {
        error_ = true;
        return Result::Error;
    }
    if (available - kFrameHeaderBytes < payload_len) {
        return Result::NeedMore;
    }
    const auto begin = buffer_.begin() + static_cast<std::ptrdiff_t>(read_pos_ + kFrameHeaderBytes);
    out.type = static_cast<MsgType>(type);
    out.payload.assign(begin, begin + static_cast<std::ptrdiff_t>(payload_len));
    read_pos_ += kFrameHeaderBytes + payload_len;
    Compact();   // quadro final: nao retem os bytes ja consumidos ate o proximo Feed
    return Result::FrameReady;
}

Bytes Encode(const HelloMsg& m) {
    Writer w;
    w.Str(m.app_version);
    w.Raw(m.client_nonce);
    w.Raw(m.share);
    return w.Take();
}

Bytes Encode(const ChallengeMsg& m) {
    Writer w;
    w.Raw(m.share);
    return w.Take();
}

Bytes Encode(const AuthMsg& m) {
    Writer w;
    w.Raw(m.proof);
    return w.Take();
}

Bytes Encode(const JoinMsg& m) {
    Writer w;
    w.Str(m.nick);
    return w.Take();
}

Bytes Encode(const WelcomeMsg& m) {
    Writer w;
    w.U16(m.peer_id);
    w.U16(static_cast<uint16_t>(m.peers.size()));
    for (const PeerInfo& p : m.peers) {
        WritePeer(w, p);
    }
    w.Raw(m.session_token);
    w.Str(m.room_name);
    return w.Take();
}

Bytes Encode(const RejectMsg& m) {
    Writer w;
    w.U8(static_cast<uint8_t>(m.reason));
    w.Str(m.detail);
    return w.Take();
}

Bytes Encode(const PingMsg& m) {
    Writer w;
    w.U64(m.token);
    return w.Take();
}

Bytes Encode(const SnapshotBeginMsg& m) {
    Writer w;
    w.U64(m.total_bytes);
    w.U32(m.crc32);
    w.U64(m.base_seq);
    w.I32(m.origin.x);
    w.I32(m.origin.y);
    return w.Take();
}

Bytes Encode(const PeerInfo& m) {
    Writer w;
    WritePeer(w, m);
    return w.Take();
}

Bytes Encode(const PeerLeftMsg& m) {
    Writer w;
    w.U16(m.peer_id);
    return w.Take();
}

Bytes Encode(const CursorMsg& m) {
    Writer w;
    w.U16(m.peer_id);
    w.F64(m.x);
    w.F64(m.y);
    w.U8(m.tool);
    w.I32(m.layer_id);
    w.U8(m.visible ? 1 : 0);
    return w.Take();
}

std::optional<HelloMsg> DecodeHello(const Bytes& p) {
    Reader r(p);
    HelloMsg m;
    m.app_version = r.Str(kMaxVersionBytes);
    m.client_nonce = r.Raw<kNonceBytes>();
    m.share = r.Raw<kPakeShareBytes>();
    return Finish(r, m);
}

std::optional<ChallengeMsg> DecodeChallenge(const Bytes& p) {
    Reader r(p);
    ChallengeMsg m;
    m.share = r.Raw<kPakeShareBytes>();
    return Finish(r, m);
}

std::optional<AuthMsg> DecodeAuth(const Bytes& p) {
    Reader r(p);
    AuthMsg m;
    m.proof = r.Raw<kAuthProofBytes>();
    return Finish(r, m);
}

std::optional<JoinMsg> DecodeJoin(const Bytes& p) {
    Reader r(p);
    JoinMsg m;
    m.nick = r.Str(kMaxNickBytes);
    return Finish(r, m, IsValidNick(m.nick));
}

std::optional<WelcomeMsg> DecodeWelcome(const Bytes& p) {
    Reader r(p);
    WelcomeMsg m;
    m.peer_id = r.U16();
    const uint16_t count = r.U16();
    bool valid = r.Ok() && count <= kMaxPeers;
    for (uint16_t i = 0; valid && i < count; ++i) {
        m.peers.push_back(ReadPeer(r, valid));
    }
    m.session_token = r.Raw<kNonceBytes>();
    m.room_name = r.Str(kMaxRoomNameBytes);
    return Finish(r, m, valid);
}

std::optional<RejectMsg> DecodeReject(const Bytes& p) {
    Reader r(p);
    RejectMsg m;
    m.reason = static_cast<RejectReason>(r.U8());
    m.detail = r.Str(kMaxReasonBytes);
    return Finish(r, m);
}

std::optional<PingMsg> DecodePing(const Bytes& p) {
    Reader r(p);
    PingMsg m;
    m.token = r.U64();
    return Finish(r, m);
}

std::optional<SnapshotBeginMsg> DecodeSnapshotBegin(const Bytes& p) {
    Reader r(p);
    SnapshotBeginMsg m;
    m.total_bytes = r.U64();
    m.crc32 = r.U32();
    m.base_seq = r.U64();
    m.origin.x = r.I32();
    m.origin.y = r.I32();
    return Finish(r, m, m.total_bytes <= kMaxSnapshotBytes);
}

std::optional<PeerInfo> DecodePeerInfo(const Bytes& p) {
    Reader r(p);
    bool valid = true;
    PeerInfo m = ReadPeer(r, valid);
    return Finish(r, m, valid);
}

std::optional<PeerLeftMsg> DecodePeerLeft(const Bytes& p) {
    Reader r(p);
    PeerLeftMsg m;
    m.peer_id = r.U16();
    return Finish(r, m);
}

std::optional<CursorMsg> DecodeCursor(const Bytes& p) {
    Reader r(p);
    CursorMsg m;
    m.peer_id = r.U16();
    m.x = r.F64();
    m.y = r.F64();
    m.tool = r.U8();
    m.layer_id = r.I32();
    const uint8_t visible = r.U8();
    m.visible = (visible != 0);
    return Finish(r, m, visible <= 1 && std::isfinite(m.x) && std::isfinite(m.y));
}

// --- Retomar depois de queda (F35) ------------------------------------------------------------

Bytes Encode(const AckMsg& m) {
    Writer w;
    w.U64(m.received);
    return w.Take();
}

Bytes Encode(const ResumeMsg& m) {
    Writer w;
    w.Str(m.nick);
    w.Raw(m.session_token);
    w.U64(m.received);
    return w.Take();
}

Bytes Encode(const ResumedMsg& m) {
    Writer w;
    w.U64(m.received);
    w.U8(m.snapshot ? 1 : 0);
    w.U8(m.document_replaced ? 1 : 0);
    w.U16(static_cast<uint16_t>(m.peers.size()));
    for (const PeerInfo& p : m.peers) {
        WritePeer(w, p);
    }
    return w.Take();
}

Bytes Encode(const PeerLinkMsg& m) {
    Writer w;
    w.U16(m.peer_id);
    w.U8(m.online ? 1 : 0);
    return w.Take();
}

std::optional<AckMsg> DecodeAck(const Bytes& p) {
    Reader r(p);
    AckMsg m;
    m.received = r.U64();
    return Finish(r, m);
}

std::optional<ResumeMsg> DecodeResume(const Bytes& p) {
    Reader r(p);
    ResumeMsg m;
    m.nick = r.Str(kMaxNickBytes);
    m.session_token = r.Raw<kNonceBytes>();
    m.received = r.U64();
    return Finish(r, m, IsValidNick(m.nick));
}

std::optional<ResumedMsg> DecodeResumed(const Bytes& p) {
    Reader r(p);
    ResumedMsg m;
    m.received = r.U64();
    const uint8_t snapshot = r.U8();
    m.snapshot = (snapshot != 0);
    const uint8_t replaced = r.U8();
    m.document_replaced = (replaced != 0);
    const uint16_t count = r.U16();
    bool valid = r.Ok() && snapshot <= 1 && replaced <= snapshot && count <= kMaxPeers;
    for (uint16_t i = 0; valid && i < count; ++i) {
        m.peers.push_back(ReadPeer(r, valid));
    }
    return Finish(r, m, valid);
}

std::optional<PeerLinkMsg> DecodePeerLink(const Bytes& p) {
    Reader r(p);
    PeerLinkMsg m;
    m.peer_id = r.U16();
    const uint8_t online = r.U8();
    m.online = (online != 0);
    return Finish(r, m, online <= 1);
}

} // namespace Draw::Coop
