// F14/C3b — codec de Linework no fio, delta do modelo e alocacao de id pelo Host, SEM rede.
// Criterio: o payload vai e volta bit a bit; entrada malformada e recusada sem crash; dois modelos
// que aplicam os mesmos deltas com o mesmo id alocado terminam identicos.

#include "../src/core/linework/linework_cut.hpp"
#include "core/linework/linework_model.hpp"
#include "net/coop_linework_messages.hpp"

#include <cassert>
#include <iostream>
#include <limits>

using namespace Draw;
using namespace Draw::Coop;

namespace {

LineworkStroke MakeStroke(uint32_t id, int nodes, double x0 = 10.0) {
    LineworkStroke s;
    s.id = id;
    s.interpolation = (id % 2 == 0) ? LineworkInterpolation::Smooth : LineworkInterpolation::Linear;
    s.is_closed = (id % 3 == 0);
    for (int i = 0; i < nodes; ++i) {
        ControlNode n;
        n.position = Vec2(x0 + i * 3.5, 20.0 + i * 1.25);
        n.pressure = 0.25f + 0.01f * i;
        n.weight = 2.0f + 0.5f * i;
        n.color = Color32(static_cast<uint8_t>(10 * i), 90, 200, 255);
        s.nodes.push_back(n);
    }
    s.bounds = ComputeStrokeBounds(s);
    return s;
}

bool SameModel(const LineworkModel& a, const LineworkModel& b) {
    if (a.Strokes().size() != b.Strokes().size()) {
        return false;
    }
    for (size_t i = 0; i < a.Strokes().size(); ++i) {
        if (!SameLineworkStroke(a.Strokes()[i], b.Strokes()[i])) {
            return false;
        }
    }
    return true;
}

} // namespace

static void TestWireRoundTrip() {
    std::cout << "[1] Payload vetorial vai e volta (nós, cor, flags, interpolação)... ";
    LineworkOpRequestMsg request;
    request.client_ref = 77;
    request.layer_id = 5;
    request.kind = LineworkOpKind::Add;
    request.stroke_id = 9;
    request.stroke = MakeStroke(9, 12);
    const Bytes payload = Encode(request);
    const auto back = DecodeLineworkOpRequest(payload);
    assert(back && back->client_ref == 77 && back->layer_id == 5 && back->kind == LineworkOpKind::Add);
    assert(SameLineworkStroke(back->stroke, request.stroke));
    assert(back->stroke.nodes.size() == 12);

    // H→* carrega o ESTADO COMPLETO do modelo (com os ids definitivos).
    LineworkOpMsg state;
    state.seq = 42;
    state.author = 2;
    state.client_ref = 77;
    state.layer_id = 5;
    state.strokes = {MakeStroke(1, 4), MakeStroke(31, 7, 100.0)};
    const Bytes state_payload = Encode(state);
    const auto state_back = DecodeLineworkOp(state_payload);
    assert(state_back && state_back->seq == 42 && state_back->author == 2 &&
           state_back->client_ref == 77 && state_back->layer_id == 5 && state_back->strokes.size() == 2);
    assert(SameLineworkStroke(state_back->strokes[0], state.strokes[0]));
    assert(SameLineworkStroke(state_back->strokes[1], state.strokes[1]));

    LineworkOpRequestMsg remove;
    remove.client_ref = 5;
    remove.layer_id = 5;
    remove.kind = LineworkOpKind::Remove;
    remove.stroke_id = 31;
    const auto rem_back = DecodeLineworkOpRequest(Encode(remove));
    assert(rem_back && rem_back->kind == LineworkOpKind::Remove && rem_back->stroke_id == 31);
    std::cout << "pedido Add " << payload.size() << " B, estado com 2 traços " << state_payload.size()
              << " B, Remove " << Encode(remove).size() << " B" << std::endl;
}

static void TestStrictValidation() {
    std::cout << "[2] Entrada malformada é recusada sem crash... ";
    LineworkOpRequestMsg good;
    good.client_ref = 1;
    good.layer_id = 2;
    good.kind = LineworkOpKind::Add;
    good.stroke_id = 4;
    good.stroke = MakeStroke(4, 3);
    const Bytes base = Encode(good);
    assert(!DecodeLineworkOpRequest(Bytes(base.begin(), base.end() - 1)));   // truncado
    assert(!DecodeLineworkOpRequest(Bytes{}));
    Bytes extra = base;
    extra.push_back(0xFF);
    assert(!DecodeLineworkOpRequest(extra));                                 // bytes sobrando

    // Contagem de nós mentirosa (diz 4097, o teto e 4096).
    Bytes lying = base;
    const size_t count_pos = 4 + 4 + 1 + 4 + 1 + 4 + 1 + 1;   // até o fechado e a interpolação
    lying[count_pos] = 0x01;
    lying[count_pos + 1] = 0x10;
    assert(!DecodeLineworkOpRequest(lying));

    // Coordenada NaN / infinita.
    LineworkOpRequestMsg nan = good;
    nan.stroke.nodes[0].position.x = std::numeric_limits<double>::quiet_NaN();
    assert(!DecodeLineworkOpRequest(Encode(nan)));
    LineworkOpRequestMsg inf = good;
    inf.stroke.nodes[0].position.y = std::numeric_limits<double>::infinity();
    assert(!DecodeLineworkOpRequest(Encode(inf)));

    // Kind invalido e interpolacao invalida.
    LineworkOpRequestMsg bad_kind = good;
    bad_kind.kind = static_cast<LineworkOpKind>(99);
    assert(!DecodeLineworkOpRequest(Encode(bad_kind)));
    LineworkOpRequestMsg bad_interp = good;
    bad_interp.stroke.interpolation = static_cast<LineworkInterpolation>(7);
    assert(!DecodeLineworkOpRequest(Encode(bad_interp)));

    // Estado: bytes sobrando, truncado e id de traco invalido (0).
    LineworkOpMsg state;
    state.seq = 1;
    state.layer_id = 2;
    state.strokes = {MakeStroke(1, 3)};
    const Bytes state_payload = Encode(state);
    Bytes state_extra = state_payload;
    state_extra.push_back(0xFF);
    assert(!DecodeLineworkOp(state_extra));
    LineworkStateJoiner joiner;
    std::optional<LineworkOpMsg> whole;
    for (const Bytes& part : SplitLineworkState(state_payload)) {
        assert(joiner.Add(part, whole));
    }
    assert(whole && Encode(*whole) == state_payload);
    assert(!joiner.Add({}, whole));            // sem o byte que diz se é o último
    assert(!joiner.Add({2, 0}, whole));        // marca desconhecida
    assert(joiner.Add({0, 1, 2, 3}, whole) && !whole);
    assert(!joiner.Add({1, 4}, whole));        // juntou, mas não é um estado
    // Quantidade de nós maior do que os bytes que restam: recusada antes de reservar memória.
    Bytes huge_count = state_payload;
    constexpr size_t kNodeCountAt = 22 + 4 + 2;
    std::fill_n(huge_count.begin() + kNodeCountAt, 4, uint8_t{0xFF});
    assert(!DecodeLineworkOp(huge_count));
    assert(!DecodeLineworkOp(Bytes(state_payload.begin(), state_payload.end() - 1)));
    LineworkOpMsg bad_id = state;
    bad_id.strokes[0].id = kInvalidStrokeId;
    assert(!DecodeLineworkOp(Encode(bad_id)));
    std::cout << "11 sabotagens recusadas" << std::endl;
}

static void TestCutTravels() {
    std::cout << "[2b] Corte pela sala: posicao na ordem de pintura e direcoes dos nos... ";
    LineworkOpRequestMsg cut;
    cut.client_ref = 1;
    cut.layer_id = 5;
    cut.stroke_id = 9;
    LineworkStroke open = MakeStroke(9, 6);
    open.is_closed = false;
    cut.stroke = RemainingPieces(open, {{2.3, 2.6}}).at(1);
    cut.stroke.nodes[0].tangent_out = Vec2(12.5, -3);
    cut.index = 1;
    const auto back = DecodeLineworkOpRequest(Encode(cut));
    assert(back && back->index == 1);
    cut.stroke.id = 9;
    assert(SameLineworkStroke(back->stroke, cut.stroke) && back->stroke.nodes[0].tangent_out->x == 12.5);
    LineworkOpRequestMsg bad = cut;
    bad.stroke.nodes[0].tangent_out = Vec2(std::numeric_limits<double>::quiet_NaN(), 0);
    assert(!DecodeLineworkOpRequest(Encode(bad)));

    LineworkModel model;
    const auto low = model.AddStroke(MakeStroke(0, 4));
    const auto high = model.AddStroke(MakeStroke(0, 5));
    LineworkDelta delta{LineworkOpKind::Add, 30, cut.stroke, {}, 1};
    assert(ApplyLineworkDelta(model, delta));
    delta = {LineworkOpKind::Add, 31, cut.stroke, {}, kLineworkTop};
    assert(ApplyLineworkDelta(model, delta));
    const auto& strokes = model.Strokes();
    assert(strokes[0].id == low && strokes[1].id == 30 && strokes[2].id == high && strokes[3].id == 31);
    std::cout << "ok" << std::endl;
}

static void TestDiff() {
    std::cout << "[3] Delta do modelo: Add / Remove / Replace / nada... ";
    LineworkModel model;
    const uint32_t a = model.AddStroke(MakeStroke(0, 4));
    const uint32_t b = model.AddStroke(MakeStroke(0, 5, 200.0));
    assert(a == 1 && b == 2);
    const auto before = CaptureLinework(model);

    LineworkStroke extra = MakeStroke(0, 6, 400.0);
    extra.id = 0;
    model.AddStroke(std::move(extra));            // Add
    LineworkStroke changed = *model.FindStroke(a);
    changed.nodes[0].position.x += 17.0;
    assert(model.ReplaceStroke(a, std::move(changed)));   // Replace
    assert(model.RemoveStroke(b));                     // Remove
    const auto after = CaptureLinework(model);

    const auto deltas = DiffLinework(before, after);
    int adds = 0, removes = 0, replaces = 0;
    for (const LineworkDelta& d : deltas) {
        adds += (d.kind == LineworkOpKind::Add);
        removes += (d.kind == LineworkOpKind::Remove);
        replaces += (d.kind == LineworkOpKind::Replace);
    }
    assert(adds == 1 && removes == 1 && replaces == 1);
    assert(DiffLinework(after, after).empty());
    std::cout << deltas.size() << " deltas (1 Add, 1 Remove, 1 Replace)" << std::endl;
}

static void TestStateReplacesModel() {
    std::cout << "[4] Estado oficial substitui o modelo (inclusive ids provisorios)... ";
    LineworkModel host;
    LineworkModel guest;
    assert(ApplyLineworkDelta(host, {LineworkOpKind::Add, 5, MakeStroke(5, 4), {}}, host.NextId()));
    assert(ApplyLineworkDelta(host, {LineworkOpKind::Add, 5, MakeStroke(5, 6, 300.0), {}}, host.NextId()));
    // O convidado ainda tem o provisorio 5; o estado do Host tem 1 e 2.
    assert(guest.AddStroke(MakeStroke(5, 4)) == 1);
    assert(ReplaceLineworkModel(guest, CaptureLinework(host)));
    assert(SameModel(host, guest));
    assert(host.NextId() == guest.NextId());
    // Estado vazio limpa tudo (rejeicao / remocao do ultimo traco).
    assert(ReplaceLineworkModel(guest, {}));
    assert(guest.Empty());
    std::cout << "modelos identicos, NextId=" << host.NextId() << std::endl;
}

int main(int, char**) {
    TestWireRoundTrip();
    TestStrictValidation();
    TestCutTravels();
    TestDiff();
    TestStateReplacesModel();
    std::cout << "CoopLinework: todos os testes passaram." << std::endl;
    return 0;
}
