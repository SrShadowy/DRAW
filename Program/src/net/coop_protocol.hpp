#pragma once

// Protocolo de fio do Draw Coop — contrato em agents/16_coop_protocol_spec.md (F14).
// Codificacao pura (sem Qt): little-endian explicito, campo a campo, sem memcpy de struct.
// Toda entrada e NAO confiavel: decodificar nunca le fora do buffer e recusa bytes sobrando.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Draw::Coop {

inline constexpr uint32_t kFrameMagic = 0x504F4344u;   // "DCOP" em little-endian
// 2 (F17): StrokeBegin leva a variação de carimbo e os hashes dos quadros da ponta animada.
// 3 (F35): Ack, Resume, Resumed e PeerLink; Welcome leva o token de sessão; StrokeBegin leva a
//          mistura na ponta do dedo (`smudge_tip_mix`).
// 4 (F21f): StrokeBegin leva o pincel que carrega tinta (`carry_ink` e `ink_charge`).
// 5 (F21g): StrokeBegin leva as cerdas (`bristle_count/spread/width/tilt`).
// 6 (F21h): StrokeBegin leva a tinta molhada (`wet_paint`, `wet_strokes`, `dry_pickup`); Commit
//           leva o relógio de secagem e CommitTile, o plano de umidade.
// 7: StrokeBegin leva o contorno do traço (cor própria, largura, dureza e opacidade).
// 8 (F52): LayerOpRequest aceita MergeVisible e Flatten (mesclar visíveis e achatar na sala).
// 9 (F41f): StrokeBegin leva as cópias da simetria (centro e a transformação de cada cópia).
//           CommitTile pode levar só a diferença para o ladrilho anterior (`ZlibXor`) e leva o
//           CRC-32 do conteúdo, que quem recebe confere depois de aplicar a diferença.
//           Quadro grande viaja em pedaços (`Fragment`), para cursor e ping passarem entre eles.
// 10: CommitTile leva a camada e pode ser só uma confirmação para o autor (`Same`) ou um ladrilho
//     que um mais novo já substituiu na fila (`Superseded`); ResyncRequest pode pedir só alguns
//     ladrilhos.
// 11 (F25): a máscara da camada. O campo da camada de traço, commit, delta, versões, conferência e
//     reenvio pode endereçar a máscara (coop_plane.hpp); Commit e DeltaSubmit levam a mudança de
//     estado dela (criada, ligada, desligada, tirada).
// 12 (F44d): DocumentReset (o anfitrião mudou o tamanho do canvas e o documento inteiro vem de novo)
//     e Resumed diz se isso aconteceu enquanto o participante estava fora.
// 13: a pasta isolada viaja no estado da camada, junto do modo de mesclagem dela; modos de mesclagem
//     novos (de Saturação a Dissolver).
// 14: máscara de pasta (as mesmas mensagens da 11, com o id de uma pasta) e gesto de Linework em lote.
// 15: os dois lados provam a senha (Hello, Challenge e Auth levam a troca do CPace) e tudo depois disso
//     vai cifrado (Sealed). O apelido, o nome da sala e o token só viajam cifrados (Join, Resume, Welcome).
// 16 (F65): StrokeBegin diz se o traço fica na área onde começou e que vão da linha fecha; quem aplica calcula a área no
//     documento dele, e o que vale é o do anfitrião. O traço novo de Linework diz a posição na ordem de
//     pintura e os nós levam as direções fixas, quando têm. A camada de Linework ganha o plano de máscara (F25).
//     O estado dela (LineworkOp) vai em pedaços e pode passar de um quadro. SnapshotBegin diz quanto o desenho andou.
// 17 (F41g): cada cópia da simetria leva também um deslocamento (espelho cuja linha não passa pelo centro das cópias).
// 18: balde, mover, filtros, liquify e colar também vão como diferença, nos dois sentidos: cada ladrilho do
//     DeltaSubmit leva o CRC-32 do conteúdo e pode vir como `ZlibXor`. Mover camada, várias ou pasta vai por
//     comando (MoveSubmit, e o deslocamento no Commit), sem pixels.
inline constexpr uint16_t kProtocolVersion = 18;
// Versao exigida no HELLO (P2 item 9). Host e Cliente usam o MESMO valor por padrao: um par de
// outra versao e recusado com RejectReason::VersionMismatch. Nao depende de QApplication, para
// valer tambem em sondas, testes e usos programaticos.
inline constexpr char kCoopAppVersion[] = "DRAW-F14/1";
inline constexpr size_t kFrameHeaderBytes = 12;
inline constexpr uint32_t kMaxFramePayload = 1u << 20;   // 1 MiB; payload maior e fatiado
inline constexpr uint16_t kDefaultPort = 24680;
inline constexpr size_t kMaxPeers = 8;                   // inclui o Host
inline constexpr size_t kMaxNickBytes = 32;
inline constexpr size_t kMaxRoomNameBytes = 64;
inline constexpr size_t kMaxVersionBytes = 32;
inline constexpr size_t kMaxReasonBytes = 128;
inline constexpr size_t kNonceBytes = 16;
inline constexpr size_t kAuthProofBytes = 32;
inline constexpr size_t kSecretBytes = 32;               // segredo e chaves da conexão
inline constexpr size_t kPakeShareBytes = 32;            // ponto do Curve25519
// Documento da sala como arquivo .draw. Quem entra guarda isto na memória antes de abrir.
inline constexpr uint64_t kMaxSnapshotBytes = 1ull << 30;   // 1 GiB
inline constexpr int kHandshakeTimeoutMs = 10000;   // desde a CONEXAO, nao desde o ultimo quadro
inline constexpr int kPingIntervalMs = 5000;
// Limite de cursores repassados por participante no Host (~60 Hz, acima dos ~30 Hz do cliente).
inline constexpr int kMinCursorRelayMs = 16;
// Janela para juntar pontos da mesa num unico quadro StrokePoints (mesa a 200 Hz = ~1-2 pontos).
inline constexpr int kStrokeBatchWindowMs = 6;
inline constexpr int kIdleTimeoutMs = 15000;
// Entrada na sala (serializar, transferir e carregar o documento) pode levar bem mais que o idle.
inline constexpr int kSnapshotTimeoutMs = 120000;
// Limiares de observabilidade de rede (avisos de lentidao e queda iminente na UI).
inline constexpr int kSlowRttWarningMs = 250;
// Sala online: o caminho passa duas vezes pelo servidor (~300 ms medidos com ele nos EUA).
inline constexpr int kSlowOnlineRttWarningMs = 400;
inline constexpr int kStallWarningMs = 6000;
inline constexpr size_t kBackpressureWarningBytes = 256 * 1024;
// Fechar com elegancia: tempo para a fila TCP (REJECT/BYE) esvaziar antes de forcar abort().
inline constexpr int kCloseGraceMs = 1500;
// Verificacao periodica de integridade das camadas raster (C4).
inline constexpr int kLayerChecksumIntervalMs = 5000;
// Protecao contra flood de handshake/autenticacao e resync.
inline constexpr int kMaxAuthFailuresPerIp = 5;
inline constexpr int kAuthBanDurationMs = 30000;
inline constexpr int kMaxUnauthPerIp = 3;
inline constexpr int kMinResyncIntervalMs = 2000;
// Retomar depois de queda (F35). Quem recebe junta os quadros de uma rajada e confirma de uma vez.
// 50 ms: medido em loopback (400 traços seguidos), com 200 ms o p95 de ida e volta subia ~10% pelos
// quadros retidos até o Ack; com 50 ms fica igual a antes da F35. São no máximo 20 Acks de 20 bytes
// por segundo, e só enquanto há tráfego.
inline constexpr int kAckDelayMs = 50;
// Prazo para voltar com o mesmo participante (id, camadas, desfazer). Depois, entra como novo.
inline constexpr int kResumeWindowMs = 60000;
// Tentativas de reconexão: espera que dobra a cada falha, até o teto.
inline constexpr int kReconnectBaseMs = 250;
inline constexpr int kReconnectMaxMs = 4000;
// Teto da fila de quadros ainda não confirmados (de cada lado, por conexão).
inline constexpr size_t kMaxResendFrames = 65536;
inline constexpr size_t kMaxResendBytes = 64u * 1024u * 1024u;
// Quanto se trata das mensagens da outra ponta antes de a janela respirar (anfitrião e convidado).
// Medido: um traço pesado que chegava de uma vez travava a do anfitrião por 1,7 s.
inline constexpr int kReadSliceMs = 8;
// Conferência de camada no convidado: cada uma lê a camada inteira. O tempo gasto vira dívida, que
// se paga com esta parcela do relógio; acima do teto, a conferência é ignorada (a próxima a repete).
inline constexpr double kMaxChecksumDebtMs = 100.0;
inline constexpr double kChecksumTimeShare = 0.1;
// Quanto o anfitrião guarda à espera de um participante ler, além de duas folhas cheias. Medido:
// um traço ocupa ~27 KB e a fila só guarda a última versão de cada ladrilho, então uma sala
// normal em conexão lenta fica muito abaixo disto.
inline constexpr size_t kMaxPeerBacklogBytes = 256u * 1024u * 1024u;

// Tempos da sessao. Padrao = constantes acima; testes encurtam para provar timeouts em segundos.
struct SessionTimeouts {
    int handshake_ms = kHandshakeTimeoutMs;
    int idle_ms = kIdleTimeoutMs;
    int snapshot_ms = kSnapshotTimeoutMs;
    int ping_interval_ms = kPingIntervalMs;
    int stroke_batch_ms = kStrokeBatchWindowMs;   // 0 = desliga o lote (um quadro por ponto)
    int close_grace_ms = kCloseGraceMs;
    int slow_rtt_ms = kSlowRttWarningMs;
    int stall_warning_ms = kStallWarningMs;
    int layer_checksum_ms = kLayerChecksumIntervalMs;   // checksum periódico do Host (testes encurtam)
    int ack_delay_ms = kAckDelayMs;
    int resume_window_ms = kResumeWindowMs;             // 0 = sem retomada (a queda encerra, como antes)
    int reconnect_base_ms = kReconnectBaseMs;
    int reconnect_max_ms = kReconnectMaxMs;
};

// Tetos da fila de reenvio (F35). Testes encurtam para provar o estouro.
struct ResendLimits {
    size_t max_frames = kMaxResendFrames;
    size_t max_bytes = kMaxResendBytes;
};

enum class MsgType : uint16_t {
    Hello = 1,
    Challenge = 2,
    Auth = 3,
    Welcome = 4,
    Reject = 5,
    Bye = 6,
    Ping = 7,
    Pong = 8,
    SnapshotBegin = 10,
    SnapshotChunk = 11,
    SnapshotEnd = 12,
    Ready = 13,
    PeerJoined = 20,
    PeerLeft = 21,
    Cursor = 23,
    // Edicao (C2) — payloads em coop_edit_messages.hpp
    RoomSettings = 24,
    StrokeBegin = 30,
    StrokePoints = 31,
    StrokeEnd = 32,
    Commit = 40,
    CommitTile = 41,
    Rejected = 42,
    LayerOpRequest = 50,
    LayerOp = 51,
    LineworkOp = 52,          // H→* (ficha 16 mensagem 52)
    LineworkOpRequest = 57,   // C→H (57-58 livres; 53-56 ja usados)
    LayerOwners = 53,
    LayerOwner = 54,
    // Estrutura de camadas (C3a) — payloads em coop_layer_tree.hpp
    LayerTree = 55,
    LayerEditRequest = 56,
    // Ferramentas não-traço, desfazer e checksum (C4) — payloads em coop_c4_messages.hpp
    DeltaSubmit = 60,
    MoveSubmit = 75,     // C→H (protocolo 18): mover camadas inteiras por comando
    UndoRequest = 61,
    LayerChecksum = 62,
    ResyncRequest = 63,
    // Ponta customizada (C2b) — payload em coop_edit_messages.hpp
    CustomTipData = 64,
    TileVersions = 65,   // H→C, depois do snapshot (coop_c4_messages.hpp)
    RedoRequest = 66,    // C→H (C4): refazer um desfazer cooperativo
    // Retomar depois de queda (F35)
    Ack = 67,            // os dois sentidos: quantos quadros confiáveis do outro lado já chegaram
    Resume = 68,         // C→H, no lugar do Join: volta com o token de sessão
    Resumed = 69,        // H→C: a sessão foi retomada (com ou sem documento inteiro a seguir)
    PeerLink = 70,       // H→*: um participante caiu e está reconectando, ou voltou
    // Transporte (protocolo 9): pedaço de um quadro grande. `u8 last` + bytes do quadro original
    // (cabeçalho incluído). Quem monta e desmonta é a CoopConnection; nunca chega aos handlers.
    Fragment = 71,
    // H→C (F44d): o documento mudou de tamanho. O que estava a caminho nos dois sentidos não vale mais e
    // o documento inteiro vem a seguir (SnapshotBegin...), com os fluxos confiáveis recomeçando do zero.
    DocumentReset = 72,
    Join = 73,           // C→H, depois da prova: entra como participante novo
    // Transporte (protocolo 15): um quadro inteiro cifrado (coop_secure_channel.hpp). Quem fecha e abre é
    // a CoopConnection; nunca chega aos handlers.
    Sealed = 74,
};

enum class PeerRole : uint8_t { Painter = 0, Spectator = 1 };

enum class RejectReason : uint8_t {
    VersionMismatch = 1,
    WrongPassword = 2,
    RoomFull = 3,
    BadNickname = 4,
    ProtocolError = 5,
    Timeout = 6,
    HostClosed = 7,
    Removed = 8,   // o anfitrião tirou da sala; pode entrar de novo com o convite
    Banned = 9,    // idem, e não entra mais enquanto a sala durar
};

using Nonce = std::array<uint8_t, kNonceBytes>;
using AuthProof = std::array<uint8_t, kAuthProofBytes>;
using PakeShare = std::array<uint8_t, kPakeShareBytes>;
using Bytes = std::vector<uint8_t>;

struct Frame {
    MsgType type = MsgType::Bye;
    Bytes payload;
};

struct PeerInfo {
    uint16_t peer_id = 0;
    std::string nick;
    uint32_t color_rgba = 0;
    PeerRole role = PeerRole::Painter;
};

// Os três primeiros vão em claro e não dizem nada sobre quem entra. Em seguida, já cifrado, o convidado
// manda Join (participante novo) ou Resume (volta de uma queda).
struct HelloMsg { std::string app_version; Nonce client_nonce{}; PakeShare share{}; };
struct ChallengeMsg { PakeShare share{}; };
struct AuthMsg { AuthProof proof{}; };
struct JoinMsg { std::string nick; };
// `session_token`: identifica esta participação para voltar depois de uma queda (F35). Não substitui
// a senha: quem volta ainda prova que a conhece.
struct WelcomeMsg {
    uint16_t peer_id = 0;
    std::vector<PeerInfo> peers;
    Nonce session_token{};
    std::string room_name;
};
struct RejectMsg { RejectReason reason = RejectReason::ProtocolError; std::string detail; };
struct PingMsg { uint64_t token = 0; };
// Quanto o desenho já andou dentro da folha desde que a sala abriu (redimensionar pelo centro). É a soma, e
// não o último passo: quem estava fora do ar em algum deles também acerta as próprias guias.
struct SheetOrigin { int32_t x = 0; int32_t y = 0; };
struct SnapshotBeginMsg {
    uint64_t total_bytes = 0;
    uint32_t crc32 = 0;
    uint64_t base_seq = 0;
    SheetOrigin origin{};
};
struct PeerLeftMsg { uint16_t peer_id = 0; };

// --- Retomar depois de queda (F35) ------------------------------------------------------------
// Cada lado numera, na ordem de envio, os quadros CONFIÁVEIS que manda (coop_reliable.hpp) e guarda
// os que o outro ainda não confirmou. `received` = quantos quadros confiáveis de quem recebe o Ack
// já chegaram a quem o envia.
struct AckMsg { uint64_t received = 0; };
// Volta de um participante: como o Join, mais o token do Welcome e quantos quadros confiáveis do
// Host ele já recebeu. Token desconhecido ou vencido = entra como participante novo.
struct ResumeMsg {
    std::string nick;
    Nonce session_token{};
    uint64_t received = 0;
};
// Resposta a um Resume aceito. `received` = quantos quadros confiáveis do convidado o Host já tem
// (o convidado reenvia do seguinte em diante). `snapshot` = o Host não tem mais o que o convidado
// perdeu: manda o documento inteiro a seguir e o fluxo do Host recomeça do zero.
struct ResumedMsg {
    uint64_t received = 0;
    bool snapshot = false;
    bool document_replaced = false;   // F44d: outro tamanho; a fila do convidado era do documento antigo
    std::vector<PeerInfo> peers;
};
struct PeerLinkMsg { uint16_t peer_id = 0; bool online = true; };

// `peer_id` vindo de um cliente e IGNORADO: o Host sobrescreve com o id da conexao ao repassar.
struct CursorMsg {
    uint16_t peer_id = 0;
    double x = 0.0;
    double y = 0.0;
    uint8_t tool = 0;
    int32_t layer_id = -1;
    bool visible = true;
};

// --- Quadro ---------------------------------------------------------------------------------

[[nodiscard]] Bytes EncodeFrame(MsgType type, const Bytes& payload);
// Tipo de um quadro já codificado (lê o cabeçalho; quadro curto demais devolve um tipo inexistente).
[[nodiscard]] MsgType FrameTypeOf(const Bytes& frame) noexcept;

// Acumula bytes de um fluxo TCP e extrai quadros completos. Erro e definitivo: quem recebe
// derruba a conexao (ficha 16 §2: nada aplicado pela metade).
class FrameDecoder {
public:
    enum class Result { NeedMore, FrameReady, Error };

    void Feed(const uint8_t* data, size_t size);
    [[nodiscard]] Result Next(Frame& out);
    [[nodiscard]] bool HasError() const noexcept { return error_; }
    // Diagnostico e testes: bytes retidos no buffer (0 = tudo consumido e liberado).
    [[nodiscard]] size_t BufferSize() const noexcept { return buffer_.size(); }

private:
    void Compact() noexcept;
    Bytes buffer_;
    size_t read_pos_ = 0;
    bool error_ = false;
};

// --- Mensagens ------------------------------------------------------------------------------
// Encode* devolve o PAYLOAD (sem cabecalho). Decode* exige consumo exato do payload.

[[nodiscard]] Bytes Encode(const HelloMsg& m);
[[nodiscard]] Bytes Encode(const ChallengeMsg& m);
[[nodiscard]] Bytes Encode(const AuthMsg& m);
[[nodiscard]] Bytes Encode(const JoinMsg& m);
[[nodiscard]] Bytes Encode(const WelcomeMsg& m);
[[nodiscard]] Bytes Encode(const RejectMsg& m);
[[nodiscard]] Bytes Encode(const PingMsg& m);
[[nodiscard]] Bytes Encode(const SnapshotBeginMsg& m);
[[nodiscard]] Bytes Encode(const PeerInfo& m);
[[nodiscard]] Bytes Encode(const PeerLeftMsg& m);
[[nodiscard]] Bytes Encode(const CursorMsg& m);
[[nodiscard]] Bytes Encode(const AckMsg& m);
[[nodiscard]] Bytes Encode(const ResumeMsg& m);
[[nodiscard]] Bytes Encode(const ResumedMsg& m);
[[nodiscard]] Bytes Encode(const PeerLinkMsg& m);

[[nodiscard]] std::optional<HelloMsg> DecodeHello(const Bytes& p);
[[nodiscard]] std::optional<ChallengeMsg> DecodeChallenge(const Bytes& p);
[[nodiscard]] std::optional<AuthMsg> DecodeAuth(const Bytes& p);
[[nodiscard]] std::optional<JoinMsg> DecodeJoin(const Bytes& p);
[[nodiscard]] std::optional<WelcomeMsg> DecodeWelcome(const Bytes& p);
[[nodiscard]] std::optional<RejectMsg> DecodeReject(const Bytes& p);
[[nodiscard]] std::optional<PingMsg> DecodePing(const Bytes& p);
[[nodiscard]] std::optional<SnapshotBeginMsg> DecodeSnapshotBegin(const Bytes& p);
[[nodiscard]] std::optional<PeerInfo> DecodePeerInfo(const Bytes& p);
[[nodiscard]] std::optional<PeerLeftMsg> DecodePeerLeft(const Bytes& p);
[[nodiscard]] std::optional<CursorMsg> DecodeCursor(const Bytes& p);
[[nodiscard]] std::optional<AckMsg> DecodeAck(const Bytes& p);
[[nodiscard]] std::optional<ResumeMsg> DecodeResume(const Bytes& p);
[[nodiscard]] std::optional<ResumedMsg> DecodeResumed(const Bytes& p);
[[nodiscard]] std::optional<PeerLinkMsg> DecodePeerLink(const Bytes& p);

// Apelido valido: 1..kMaxNickBytes bytes, sem caracteres de controle.
[[nodiscard]] bool IsValidNick(const std::string& nick) noexcept;

} // namespace Draw::Coop
