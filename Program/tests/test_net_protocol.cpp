// F14/C1 — protocolo de fio do Draw Coop (agents/16_coop_protocol_spec.md).
// Ida e volta de cada mensagem, quadros fatiados, e TODA entrada malformada recusada sem travar.

#include "net/coop_address.hpp"
#include "net/coop_auth.hpp"
#include "net/coop_protocol.hpp"
#include "net/coop_reliable.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

using namespace Draw::Coop;

namespace {

constexpr int kFuzzRounds = 20000;
constexpr size_t kFuzzMaxBytes = 96;
constexpr uint32_t kFuzzSeed = 20261201u;

Nonce MakeNonce(uint8_t base) {
    Nonce n{};
    for (size_t i = 0; i < n.size(); ++i) {
        n[i] = static_cast<uint8_t>(base + i);
    }
    return n;
}

PeerInfo MakePeer(uint16_t id, const std::string& nick) {
    PeerInfo p;
    p.peer_id = id;
    p.nick = nick;
    p.color_rgba = 0x11223344u + id;
    p.role = (id % 2 == 0) ? PeerRole::Painter : PeerRole::Spectator;
    return p;
}

bool SamePeer(const PeerInfo& a, const PeerInfo& b) {
    return a.peer_id == b.peer_id && a.nick == b.nick && a.color_rgba == b.color_rgba && a.role == b.role;
}

// Todo prefixo estrito do payload e todo payload com 1 byte a mais precisam ser recusados.
template <typename Decoder>
void AssertStrict(const Bytes& payload, Decoder decode) {
    assert(decode(payload).has_value());
    for (size_t len = 0; len < payload.size(); ++len) {
        const Bytes prefix(payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(len));
        assert(!decode(prefix).has_value());
    }
    Bytes longer = payload;
    longer.push_back(0);
    assert(!decode(longer).has_value());
}

} // namespace

static void TestMessageRoundTrips() {
    std::cout << "[Teste 1] Ida e volta de cada mensagem da C1 (e prefixos/sobras recusados)..." << std::endl;

    HelloMsg hello{"0.1.0", MakeNonce(7), {}};
    hello.share.fill(0x5A);
    const auto h = DecodeHello(Encode(hello));
    assert(h && h->app_version == hello.app_version && h->client_nonce == hello.client_nonce && h->share == hello.share);
    AssertStrict(Encode(hello), DecodeHello);

    ChallengeMsg challenge;
    challenge.share.fill(0xC3);
    const auto c = DecodeChallenge(Encode(challenge));
    assert(c && c->share == challenge.share);
    AssertStrict(Encode(challenge), DecodeChallenge);

    AuthMsg auth;
    auth.proof.fill(0xAB);
    const auto a = DecodeAuth(Encode(auth));
    assert(a && a->proof == auth.proof);
    AssertStrict(Encode(auth), DecodeAuth);

    const auto j = DecodeJoin(Encode(JoinMsg{"Shadowy"}));
    assert(j && j->nick == "Shadowy");
    AssertStrict(Encode(JoinMsg{"Shadowy"}), DecodeJoin);

    WelcomeMsg welcome;
    welcome.peer_id = 3;
    welcome.peers = {MakePeer(0, "Host"), MakePeer(3, "Ana"), MakePeer(5, "Bia")};
    welcome.session_token = MakeNonce(90);
    welcome.room_name = "Sala do Shadowy";
    const auto w = DecodeWelcome(Encode(welcome));
    assert(w && w->peer_id == 3 && w->peers.size() == 3);
    assert(w->session_token == welcome.session_token && w->room_name == welcome.room_name);
    for (size_t i = 0; i < 3; ++i) {
        assert(SamePeer(w->peers[i], welcome.peers[i]));
    }
    AssertStrict(Encode(welcome), DecodeWelcome);

    const RejectMsg reject{RejectReason::WrongPassword, "senha incorreta"};
    const auto r = DecodeReject(Encode(reject));
    assert(r && r->reason == RejectReason::WrongPassword && r->detail == reject.detail);

    const auto ping = DecodePing(Encode(PingMsg{0x0102030405060708ull}));
    assert(ping && ping->token == 0x0102030405060708ull);

    const SnapshotBeginMsg snap{123456789ull, 0xDEADBEEFu, 42ull, {-7, 200}};
    const auto s = DecodeSnapshotBegin(Encode(snap));
    assert(s && s->total_bytes == snap.total_bytes && s->crc32 == snap.crc32 && s->base_seq == 42ull);
    AssertStrict(Encode(snap), DecodeSnapshotBegin);

    const PeerInfo joined = MakePeer(6, "Caio");
    const auto pj = DecodePeerInfo(Encode(joined));
    assert(pj && SamePeer(*pj, joined));

    const auto pl = DecodePeerLeft(Encode(PeerLeftMsg{6}));
    assert(pl && pl->peer_id == 6);

    CursorMsg cursor;
    cursor.peer_id = 5;
    cursor.x = 123.456;
    cursor.y = -0.0625;
    cursor.tool = 9;
    cursor.layer_id = -1;
    cursor.visible = false;
    const auto cu = DecodeCursor(Encode(cursor));
    assert(cu && cu->peer_id == 5 && cu->x == cursor.x && cu->y == cursor.y);
    assert(cu->tool == 9 && cu->layer_id == -1 && !cu->visible);
    AssertStrict(Encode(cursor), DecodeCursor);
}

// F35: mensagens de retomada e a fila confiável.
static void TestResumeMessagesAndOutbox() {
    std::cout << "[Teste 1b] Mensagens de retomada (F35) e fila confiável..." << std::endl;

    const auto ack = DecodeAck(Encode(AckMsg{0x0102030405060708ull}));
    assert(ack && ack->received == 0x0102030405060708ull);
    AssertStrict(Encode(AckMsg{7}), DecodeAck);

    const ResumeMsg resume{"Ana", MakeNonce(60), 41};
    const auto rs = DecodeResume(Encode(resume));
    assert(rs && rs->nick == resume.nick);
    assert(rs->session_token == resume.session_token);
    assert(rs->received == 41);
    AssertStrict(Encode(resume), DecodeResume);
    ResumeMsg bad_nick = resume;
    bad_nick.nick = "linha\nquebrada";
    assert(!DecodeResume(Encode(bad_nick)).has_value());

    ResumedMsg resumed;
    resumed.received = 12;
    resumed.snapshot = true;
    resumed.peers = {MakePeer(0, "Host"), MakePeer(3, "Ana")};
    const auto rd = DecodeResumed(Encode(resumed));
    assert(rd && rd->received == 12 && rd->snapshot && rd->peers.size() == 2);
    assert(SamePeer(rd->peers[1], resumed.peers[1]));
    AssertStrict(Encode(resumed), DecodeResumed);
    Bytes bad_flag = Encode(resumed);
    bad_flag[sizeof(uint64_t)] = 2;   // o booleano só aceita 0 ou 1
    assert(!DecodeResumed(bad_flag).has_value());
    // F44d: documento trocado só existe junto com o documento inteiro.
    resumed.document_replaced = true;
    const auto replaced = DecodeResumed(Encode(resumed));
    assert(replaced && replaced->snapshot && replaced->document_replaced);
    resumed.snapshot = false;
    assert(!DecodeResumed(Encode(resumed)).has_value());
    ResumedMsg crowded = resumed;
    crowded.peers.assign(kMaxPeers + 1, MakePeer(1, "X"));
    assert(!DecodeResumed(Encode(crowded)).has_value());

    const auto link = DecodePeerLink(Encode(PeerLinkMsg{5, false}));
    assert(link && link->peer_id == 5 && !link->online);
    AssertStrict(Encode(PeerLinkMsg{5, true}), DecodePeerLink);

    // Cada sentido tem a sua lista de quadros confiáveis; presença, cursor e ping ficam de fora.
    assert(IsReliableFromGuest(MsgType::StrokePoints) && IsReliableFromGuest(MsgType::UndoRequest));
    assert(!IsReliableFromGuest(MsgType::Cursor) && !IsReliableFromGuest(MsgType::ResyncRequest));
    assert(!IsReliableFromGuest(MsgType::Ack) && !IsReliableFromGuest(MsgType::Commit));
    assert(IsReliableFromHost(MsgType::CommitTile) && IsReliableFromHost(MsgType::Rejected));
    assert(!IsReliableFromHost(MsgType::PeerJoined) && !IsReliableFromHost(MsgType::StrokePoints));
    assert(!IsReliableFromHost(MsgType::LayerChecksum) && !IsReliableFromHost(MsgType::Ack));

    // Fila: confirma em ordem, recusa número fora da faixa, reenvia do ponto pedido.
    const auto frame_of = [](uint8_t fill) { return std::make_shared<const Bytes>(Bytes(10, fill)); };
    ReliableOutbox outbox(ResendLimits{4, 1000});
    for (uint8_t i = 1; i <= 3; ++i) {
        assert(outbox.Push(frame_of(i)));
    }
    assert(outbox.SentCount() == 3 && outbox.PendingFrames() == 3 && outbox.PendingBytes() == 30);
    assert(!outbox.Acknowledge(4));                      // mais do que foi enviado
    assert(outbox.Acknowledge(1) && outbox.PendingFrames() == 2);
    assert(!outbox.Acknowledge(0));                      // voltar atrás
    std::vector<uint8_t> resent;
    outbox.ForEachAfter(2, [&resent](const SharedFrame& f) { resent.push_back(f->front()); });
    assert(resent == std::vector<uint8_t>{3});
    assert(outbox.CanResendAfter(1) && outbox.CanResendAfter(3) && !outbox.CanResendAfter(0));
    // Estouro (5 pendentes, teto 4): larga a fila, continua contando, e só dá para retomar do fim.
    assert(outbox.Push(frame_of(4)) && outbox.Push(frame_of(5)));
    assert(!outbox.Push(frame_of(6)));
    assert(outbox.SentCount() == 6 && outbox.PendingFrames() == 0 && outbox.PendingBytes() == 0);
    assert(!outbox.CanResendAfter(3) && outbox.CanResendAfter(6));
    assert(outbox.Acknowledge(2) && outbox.AckedCount() == 2);   // confirmação atrasada ainda vale
    assert(outbox.Push(frame_of(7)) && outbox.CanResendAfter(6) && !outbox.CanResendAfter(5));
    // Teto de bytes.
    ReliableOutbox small(ResendLimits{100, 25});
    assert(small.Push(frame_of(1)) && small.Push(frame_of(2)) && !small.Push(frame_of(3)));
    outbox.Reset();
    assert(outbox.SentCount() == 0 && outbox.AckedCount() == 0 && outbox.CanResendAfter(0));
}

static void TestLittleEndianLayout() {
    std::cout << "[Teste 2] Layout little-endian fixo do cabecalho..." << std::endl;
    const Bytes frame = EncodeFrame(MsgType::Ping, Encode(PingMsg{1}));
    assert(frame.size() == kFrameHeaderBytes + sizeof(uint64_t));
    // Versão 18: balde, mover e filtros como diferença; a 17 foi o deslocamento de cada cópia da simetria (F41g); a 16 foi a borracha que fica na área onde começou (F65); a 15 foi a senha provada pelos dois lados e conexão cifrada; a 14 foi a máscara de pasta e gesto de Linework em lote; a 13 foi a pasta isolada no estado da camada; a 12 foi redimensionar o canvas na sala (F44d); a 11 foi a máscara de camada na sala (F25); a 10 foi confirmação ao autor e ladrilho ultrapassado na fila, a 9 as cópias da simetria no
    // começo do traço (F41f), a 8 mesclar visíveis e achatar na sala (F52), a 7 o contorno do traço, a 6 a F21h (umidade), a 5 a F21g (cerdas), a 4 a F21f
    // (carry_ink) e a 3 a F35 (retomada).
    const Bytes expected_header = {'D', 'C', 'O', 'P', 18, 0, 7, 0, 8, 0, 0, 0};
    assert(Bytes(frame.begin(), frame.begin() + kFrameHeaderBytes) == expected_header);
}

static void TestFrameDecoderStreaming() {
    std::cout << "[Teste 3] Quadros chegando byte a byte e varios por leitura..." << std::endl;
    Bytes stream;
    for (uint64_t i = 0; i < 5; ++i) {
        const Bytes f = EncodeFrame(MsgType::Ping, Encode(PingMsg{i}));
        stream.insert(stream.end(), f.begin(), f.end());
    }
    const Bytes empty = EncodeFrame(MsgType::Ready, {});
    stream.insert(stream.end(), empty.begin(), empty.end());

    FrameDecoder byte_by_byte;
    std::vector<Frame> got;
    for (uint8_t b : stream) {
        byte_by_byte.Feed(&b, 1);
        Frame f;
        while (byte_by_byte.Next(f) == FrameDecoder::Result::FrameReady) {
            got.push_back(f);
        }
    }
    assert(got.size() == 6);
    for (uint64_t i = 0; i < 5; ++i) {
        assert(got[i].type == MsgType::Ping && DecodePing(got[i].payload)->token == i);
    }
    assert(got[5].type == MsgType::Ready && got[5].payload.empty());

    FrameDecoder all_at_once;
    all_at_once.Feed(stream.data(), stream.size());
    size_t count = 0;
    Frame f;
    while (all_at_once.Next(f) == FrameDecoder::Result::FrameReady) {
        ++count;
    }
    assert(count == 6 && !all_at_once.HasError());
}

static void TestFrameDecoderRejects() {
    std::cout << "[Teste 4] Magic, versao e tamanho invalidos derrubam o fluxo..." << std::endl;
    const Bytes good = EncodeFrame(MsgType::Ping, Encode(PingMsg{1}));
    const auto expect_error = [](Bytes bytes) {
        FrameDecoder d;
        d.Feed(bytes.data(), bytes.size());
        Frame f;
        assert(d.Next(f) == FrameDecoder::Result::Error);
        assert(d.HasError());
        // Erro e definitivo: mais bytes validos nao "consertam" a conexao.
        const Bytes more = EncodeFrame(MsgType::Ping, Encode(PingMsg{2}));
        d.Feed(more.data(), more.size());
        assert(d.Next(f) == FrameDecoder::Result::Error);
    };
    Bytes bad_magic = good;
    bad_magic[0] ^= 0xFF;
    expect_error(bad_magic);
    Bytes bad_version = good;
    bad_version[4] = static_cast<uint8_t>(kProtocolVersion + 1);
    expect_error(bad_version);

    // Tamanho acima do limite: recusa JA no cabecalho, sem esperar (nem alocar) o payload.
    const uint32_t over = kMaxFramePayload + 1;
    Bytes too_big = {'D', 'C', 'O', 'P', static_cast<uint8_t>(kProtocolVersion), 0, 7, 0};
    for (size_t i = 0; i < sizeof(over); ++i) {
        too_big.push_back(static_cast<uint8_t>(over >> (8 * i)));
    }
    expect_error(too_big);
}

static void TestSemanticLimits() {
    std::cout << "[Teste 5] Apelido, quantidade de peers, cursor e snapshot fora do limite..." << std::endl;
    assert(IsValidNick("Ana"));
    assert(!IsValidNick(""));
    assert(!IsValidNick(std::string(kMaxNickBytes + 1, 'a')));
    assert(!IsValidNick(std::string("Ana\nBia")));
    assert(!DecodeJoin(Encode(JoinMsg{""})).has_value());
    assert(!DecodeJoin(Encode(JoinMsg{std::string(kMaxNickBytes + 1, 'x')})).has_value());

    WelcomeMsg crowded;
    for (uint16_t i = 0; i <= kMaxPeers; ++i) {
        crowded.peers.push_back(MakePeer(i, "P" + std::to_string(i)));
    }
    assert(!DecodeWelcome(Encode(crowded)).has_value());

    CursorMsg nan_cursor;
    nan_cursor.x = std::numeric_limits<double>::quiet_NaN();
    assert(!DecodeCursor(Encode(nan_cursor)).has_value());
    CursorMsg inf_cursor;
    inf_cursor.y = std::numeric_limits<double>::infinity();
    assert(!DecodeCursor(Encode(inf_cursor)).has_value());
    Bytes bad_visible = Encode(CursorMsg{});
    bad_visible.back() = 2;
    assert(!DecodeCursor(bad_visible).has_value());

    assert(!DecodeSnapshotBegin(Encode(SnapshotBeginMsg{kMaxSnapshotBytes + 1, 0, 0})).has_value());
}

static void TestFuzzNeverCrashes() {
    std::cout << "[Teste 6] Fuzz: bytes aleatorios em todos os decodificadores..." << std::endl;
    uint32_t state = kFuzzSeed;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    size_t frames = 0;
    for (int round = 0; round < kFuzzRounds; ++round) {
        Bytes junk(next() % kFuzzMaxBytes);
        for (uint8_t& b : junk) {
            b = static_cast<uint8_t>(next());
        }
        (void)DecodeHello(junk);
        (void)DecodeChallenge(junk);
        (void)DecodeAuth(junk);
        (void)DecodeJoin(junk);
        (void)DecodeWelcome(junk);
        (void)DecodeReject(junk);
        (void)DecodePing(junk);
        (void)DecodeSnapshotBegin(junk);
        (void)DecodePeerInfo(junk);
        (void)DecodePeerLeft(junk);
        (void)DecodeCursor(junk);

        // Cabecalho valido com payload aleatorio: o decodificador entrega, a mensagem decide.
        FrameDecoder d;
        const Bytes frame = EncodeFrame(static_cast<MsgType>(next() % 32), junk);
        d.Feed(frame.data(), frame.size());
        Frame f;
        if (d.Next(f) == FrameDecoder::Result::FrameReady) {
            ++frames;
        }
    }
    assert(frames == static_cast<size_t>(kFuzzRounds));
    std::cout << "  " << kFuzzRounds << " entradas aleatorias sem travar" << std::endl;
}

static void TestAuthProof() {
    std::cout << "[Teste 7] Prova de senha: mesma senha, mesmas chaves; senha diferente, nada em comum..." << std::endl;
    const Nonce nonce = MakeNonce(1);
    const auto exchange = [](const std::string& guest_password, const Nonce& guest_nonce,
                             const std::string& host_password, const Nonce& host_nonce) {
        const PakeExchange guest(PakeRole::Guest, guest_password, guest_nonce);
        const PakeExchange host(PakeRole::Host, host_password, host_nonce);
        const auto a = guest.Finish(host.Share());
        const auto b = host.Finish(guest.Share());
        assert(a && b);
        assert(a->guest_to_host != a->host_to_guest);
        const bool same = ProofEquals(a->guest_proof, b->guest_proof);
        assert(same == (a->guest_to_host == b->guest_to_host && a->host_to_guest == b->host_to_guest));
        return same;
    };
    assert(exchange("segredo", nonce, "segredo", nonce));
    assert(exchange("", nonce, "", nonce));   // sala sem senha: so na propria maquina
    assert(!exchange("segredo", nonce, "outro", nonce));
    assert(!exchange("segredo", nonce, "segredo", MakeNonce(2)));
}

static void TestAddressesAndFormatting() {
    std::cout << "[Teste 8] Classificacao de interfaces virtuais, IPv6 e FormatHostPort..." << std::endl;
    assert(ClassifyNetwork(0x64640102u, "tailscale0", "Tailscale") == NetworkKind::Tailscale);
    assert(ClassifyNetwork(0xAC110001u, "docker0", "docker0") == NetworkKind::VirtualAdapter);
    assert(ClassifyNetwork(0xC0A87A01u, "virbr0", "virbr0") == NetworkKind::VirtualAdapter);
    assert(ClassifyNetwork(0xC0A83801u, "vboxnet0", "vboxnet0") == NetworkKind::VirtualAdapter);
    assert(ClassifyNetwork(0xAC140A02u, "eth0", "vEthernet (WSL)") == NetworkKind::VirtualAdapter);
    assert(ClassifyNetwork(0xC0A80132u, "wlan0", "Wi-Fi") == NetworkKind::LocalNetwork);

    assert(ClassifyAddress(QHostAddress("fd7a:115c:a1e0::1"), "tailscale0", "Tailscale") ==
           NetworkKind::Tailscale);
    assert(ClassifyAddress(QHostAddress("fd00::10"), "wlan0", "Wi-Fi") == NetworkKind::LocalNetwork);
    assert(ClassifyAddress(QHostAddress("2001:db8::10"), "eth0", "Ethernet") == NetworkKind::Other);

    QString host;
    uint16_t port = 0;
    const QString formatted_v6 = FormatHostPort("fd7a:115c:a1e0::1", kDefaultPort);
    assert(formatted_v6 == "[fd7a:115c:a1e0::1]:24680");
    assert(ParseHostPort(formatted_v6, host, port) && host == "fd7a:115c:a1e0::1" && port == kDefaultPort);

    const QString formatted_dns = FormatHostPort("amigo.tailnet.ts.net", 25000);
    assert(formatted_dns == "amigo.tailnet.ts.net:25000");
    assert(ParseHostPort(formatted_dns, host, port) && host == "amigo.tailnet.ts.net" && port == 25000);
}

int main(int, char**) {
    TestMessageRoundTrips();
    TestResumeMessagesAndOutbox();
    TestLittleEndianLayout();
    TestFrameDecoderStreaming();
    TestFrameDecoderRejects();
    TestSemanticLimits();
    TestFuzzNeverCrashes();
    TestAuthProof();
    TestAddressesAndFormatting();
    std::cout << "NetProtocol: todos os testes passaram." << std::endl;
    return 0;
}
