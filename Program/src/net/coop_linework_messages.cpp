// Codificacao de Linework no fio (F14/C3b) e calculo do delta.

#include "coop_linework_messages.hpp"
#include "coop_wire.hpp"

#include <algorithm>
#include <utility>

namespace Draw::Coop {

namespace {

// Tamanhos no fio (WriteNodes e Encode, logo abaixo).
constexpr size_t kStateHeaderBytes = 22;    // seq, autor, referência, camada e quantidade de traços
constexpr size_t kStrokeHeaderBytes = 10;   // id, fechado, interpolação e quantidade de nós
constexpr size_t kNodeBytes = 37;           // quatro F64, a cor e quais direções seguem
constexpr size_t kTangentBytes = 16;
// Pedaço do estado: um byte (é o último?) e os bytes. A folga é para o cabeçalho do canal confiável.
constexpr size_t kStatePartBytes = kMaxFramePayload / 2;
constexpr uint8_t kLastPart = 1;
constexpr uint8_t kHasTangentIn = 1;
constexpr uint8_t kHasTangentOut = 2;

size_t StrokeWireBytes(const LineworkStroke& s) noexcept {
    size_t bytes = kStrokeHeaderBytes + s.nodes.size() * kNodeBytes;
    for (const ControlNode& n : s.nodes) {
        bytes += (n.tangent_in ? kTangentBytes : 0) + (n.tangent_out ? kTangentBytes : 0);
    }
    return bytes;
}

// float -> double -> float e exato: evita adicionar F32 ao Writer e mantém o payload canônico.
void WriteNodes(Writer& w, const LineworkStroke& s) {
    w.U8(s.is_closed ? 1 : 0);
    w.U8(static_cast<uint8_t>(s.interpolation));
    w.U32(static_cast<uint32_t>(s.nodes.size()));
    for (const ControlNode& n : s.nodes) {
        w.F64(n.position.x);
        w.F64(n.position.y);
        w.F64(static_cast<double>(n.pressure));
        w.F64(static_cast<double>(n.weight));
        w.U8(n.color.r);
        w.U8(n.color.g);
        w.U8(n.color.b);
        w.U8(n.color.a);
        w.U8(static_cast<uint8_t>((n.tangent_in ? kHasTangentIn : 0) | (n.tangent_out ? kHasTangentOut : 0)));
        for (const std::optional<Vec2>* tangent : {&n.tangent_in, &n.tangent_out}) {
            if (*tangent) {
                w.F64((*tangent)->x);
                w.F64((*tangent)->y);
            }
        }
    }
}

bool ReadNodes(Reader& r, LineworkStroke& s, size_t max_nodes) {
    const uint8_t closed = r.U8();
    const uint8_t interpolation = r.U8();
    const uint32_t count = r.U32();
    if (!r.Ok() || closed > 1 || interpolation > kMaxLineworkInterpolation ||
        count == 0 || count > max_nodes) {
        return false;
    }
    // NAO resetar `s`: o chamador pode ja ter preenchido o id (estado H→*).
    s.is_closed = (closed != 0);
    s.interpolation = static_cast<LineworkInterpolation>(interpolation);
    s.nodes.clear();
    s.nodes.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        ControlNode n;
        n.position.x = r.F64();
        n.position.y = r.F64();
        n.pressure = static_cast<float>(r.F64());
        n.weight = static_cast<float>(r.F64());
        n.color.r = r.U8();
        n.color.g = r.U8();
        n.color.b = r.U8();
        n.color.a = r.U8();
        const uint8_t tangents = r.U8();
        if (!r.Ok() || tangents > (kHasTangentIn | kHasTangentOut)) {
            return false;
        }
        for (const auto& [bit, tangent] : {std::pair{kHasTangentIn, &n.tangent_in}, std::pair{kHasTangentOut, &n.tangent_out}}) {
            if (tangents & bit) {
                const double x = r.F64();
                *tangent = Vec2(x, r.F64());
            }
        }
        if (!r.Ok()) {
            return false;
        }
        s.nodes.push_back(n);
    }
    // Os limites do traço ficam para o modelo, ao guardar: aqui ainda nem se sabe se o autor pode.
    return IsValidStroke(s);
}

template <typename T>
std::optional<T> Finish(const Reader& r, T value, bool valid) {
    if (!valid || !r.Done()) {
        return std::nullopt;
    }
    return value;
}

} // namespace

Bytes Encode(const LineworkOpRequestMsg& m) {
    Writer w;
    w.U32(m.client_ref);
    w.I32(m.layer_id);
    w.U8(static_cast<uint8_t>(m.kind));
    w.U32(m.stroke_id);
    w.U8(m.more_follow ? 1 : 0);
    w.U32(m.index);
    if (m.kind != LineworkOpKind::Remove) {
        WriteNodes(w, m.stroke);
    }
    return w.Take();
}

Bytes Encode(const LineworkOpMsg& m) {
    Writer w;
    w.U64(m.seq);
    w.U16(m.author);
    w.U32(m.client_ref);
    w.I32(m.layer_id);
    w.U32(static_cast<uint32_t>(m.strokes.size()));
    for (const LineworkStroke& s : m.strokes) {
        w.U32(s.id);
        WriteNodes(w, s);
    }
    return w.Take();
}

std::optional<LineworkOpRequestMsg> DecodeLineworkOpRequest(const Bytes& p) {
    Reader r(p);
    LineworkOpRequestMsg m;
    m.client_ref = r.U32();
    m.layer_id = r.I32();
    const uint8_t raw_kind = r.U8();
    m.stroke_id = r.U32();
    const uint8_t raw_more = r.U8();
    m.more_follow = raw_more == 1;
    m.index = r.U32();
    m.kind = static_cast<LineworkOpKind>(raw_kind);
    bool ok = r.Ok() && raw_more <= 1 && raw_kind >= static_cast<uint8_t>(LineworkOpKind::Add) &&
              raw_kind <= kMaxLineworkOpKind;
    if (ok && m.kind != LineworkOpKind::Remove) {
        ok = ReadNodes(r, m.stroke, kMaxLineworkOpNodes);
        m.stroke.id = m.stroke_id;
    }
    return Finish(r, std::move(m), ok);
}

std::optional<LineworkOpMsg> DecodeLineworkOp(const Bytes& p) {
    Reader r(p);
    LineworkOpMsg m;
    m.seq = r.U64();
    m.author = r.U16();
    m.client_ref = r.U32();
    m.layer_id = r.I32();
    const uint32_t count = r.U32();
    bool ok = r.Ok();
    for (uint32_t i = 0; ok && i < count; ++i) {
        LineworkStroke s;
        s.id = r.U32();
        // Quantos nós ainda cabem no que falta ler: a quantidade declarada não reserva memória à toa.
        ok = r.Ok() && s.id != kInvalidStrokeId && ReadNodes(r, s, (p.size() - r.Position()) / kNodeBytes);
        m.strokes.push_back(std::move(s));
    }
    return Finish(r, std::move(m), ok);
}

std::vector<Bytes> SplitLineworkState(const Bytes& state) {
    std::vector<Bytes> parts;
    for (size_t sent = 0; sent < state.size();) {
        const size_t length = std::min(kStatePartBytes, state.size() - sent);
        const auto begin = state.begin() + static_cast<std::ptrdiff_t>(sent);
        sent += length;
        Bytes part;
        part.reserve(length + 1);
        part.push_back(sent == state.size() ? kLastPart : 0);
        part.insert(part.end(), begin, begin + static_cast<std::ptrdiff_t>(length));
        parts.push_back(std::move(part));
    }
    return parts;
}

bool LineworkStateJoiner::Add(const Bytes& part, std::optional<LineworkOpMsg>& whole) {
    whole.reset();
    if (part.size() < 2 || part.front() > kLastPart ||
        gathered_.size() + part.size() - 1 > kMaxLineworkStateBytes) {
        return false;
    }
    gathered_.insert(gathered_.end(), part.begin() + 1, part.end());
    if (part.front() != kLastPart) {
        return true;
    }
    whole = DecodeLineworkOp(std::exchange(gathered_, {}));
    return whole.has_value();
}

bool LineworkStateFits(const LineworkModel& model, const LineworkOpRequestMsg& request) noexcept {
    size_t bytes = kStateHeaderBytes + StrokeWireBytes(request.stroke);
    for (const LineworkStroke& stroke : model.Strokes()) {
        if (request.kind == LineworkOpKind::Replace && stroke.id == request.stroke_id) {
            continue;
        }
        bytes += StrokeWireBytes(stroke);
    }
    return bytes <= kMaxLineworkRequestStateBytes;
}

std::vector<LineworkStroke> CaptureLinework(const LineworkModel& model) {
    return model.Strokes();
}

bool SameLineworkStroke(const LineworkStroke& a, const LineworkStroke& b) noexcept {
    if (a.id != b.id || a.is_closed != b.is_closed || a.interpolation != b.interpolation ||
        a.nodes.size() != b.nodes.size()) {
        return false;
    }
    return std::equal(a.nodes.begin(), a.nodes.end(), b.nodes.begin(), SameNode);
}

std::vector<LineworkDelta> DiffLinework(const std::vector<LineworkStroke>& before,
                                        const std::vector<LineworkStroke>& after) {
    std::vector<LineworkDelta> deltas;
    for (const LineworkStroke& old : before) {
        const auto it = std::find_if(after.begin(), after.end(),
                                    [&](const LineworkStroke& s) { return s.id == old.id; });
        if (it == after.end()) {
            deltas.push_back({LineworkOpKind::Remove, old.id, {}, {}});
        } else if (!SameLineworkStroke(old, *it)) {
            deltas.push_back({LineworkOpKind::Replace, old.id, *it, {}});
        }
    }
    for (const LineworkStroke& fresh : after) {
        const auto it = std::find_if(before.begin(), before.end(),
                                    [&](const LineworkStroke& s) { return s.id == fresh.id; });
        if (it == before.end()) {
            deltas.push_back({LineworkOpKind::Add, fresh.id, fresh, {}});
        }
    }
    return deltas;
}

bool ApplyLineworkDelta(LineworkModel& model, const LineworkDelta& delta, uint32_t force_id) {
    LineworkStroke stroke = delta.stroke;
    switch (delta.kind) {
        case LineworkOpKind::Add: {
            stroke.id = (force_id != 0) ? force_id : delta.stroke_id;
            if (stroke.id == kInvalidStrokeId || model.FindStroke(stroke.id)) {
                return false;
            }
            return model.InsertStroke(std::move(stroke), delta.index);
        }
        case LineworkOpKind::Remove:
            return model.RemoveStroke(delta.stroke_id).has_value();
        case LineworkOpKind::Replace:
            return model.ReplaceStroke(delta.stroke_id, std::move(stroke)).has_value();
    }
    return false;
}

bool ReplaceLineworkModel(LineworkModel& model, std::vector<LineworkStroke> strokes) {
    return model.Assign(std::move(strokes));
}

} // namespace Draw::Coop
