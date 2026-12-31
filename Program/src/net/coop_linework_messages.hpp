#pragma once

// F14/C3b — Linework (camada vetorial) no Draw Coop (ficha 16, mensagens 52/57).
// Trafega o MODELO (nos de controle), nao os pixels: a rasterizacao usa double/float/lround e pode
// divergir 1 canal entre Linux e Windows. Os tiles oficiais continuam vindo no COMMIT do Host.
//
// Desenho (igual ao LAYER_TREE da C3a): o convidado manda a INTENCAO (um delta por transacao);
// o Host aplica no modelo oficial, aloca o LineworkStrokeId (invariante I1) e difunde o ESTADO
// COMPLETO. Todos substituem o seu — inclusive o autor, cuja previa usava um id provisorio.
// Assim nao ha colisao de ids, rejeicao se corrige sozinha e a convergencia e por construcao.

#include "coop_edit_messages.hpp"

#include "../core/linework/linework_model.hpp"

#include <vector>

namespace Draw::Coop {

// Teto de nos por traco no PEDIDO de um convidado (o .draw aceita bem mais; na rede nao ha motivo).
inline constexpr size_t kMaxLineworkOpNodes = 4096;
// Até que tamanho os pedidos dos convidados deixam uma camada crescer (~110 mil âncoras). Só a deles:
// o anfitrião pode ter aberto ou desenhado mais do que isso.
inline constexpr size_t kMaxLineworkRequestStateBytes = 4u * 1024u * 1024u;
// O maior estado que se manda e se aceita (~900 mil âncoras): quem recebe junta os pedaços na memória.
inline constexpr size_t kMaxLineworkStateBytes = 32u * 1024u * 1024u;
inline constexpr uint8_t kMaxLineworkInterpolation = 1;

enum class LineworkOpKind : uint8_t { Add = 1, Remove = 2, Replace = 3 };
inline constexpr uint8_t kMaxLineworkOpKind = static_cast<uint8_t>(LineworkOpKind::Replace);

// Posição "por cima de todos" no fio.
inline constexpr uint32_t kLineworkTop = 0xFFFFFFFFu;

// C -> H (57). `stroke_id`: definitivo em Remove/Replace; provisorio (gerado localmente) em Add.
struct LineworkOpRequestMsg {
    uint32_t client_ref = 0;
    int32_t layer_id = -1;
    LineworkOpKind kind = LineworkOpKind::Add;
    uint32_t stroke_id = 0;
    // Protocolo 14: seguem outras operações do mesmo gesto. O Host aplica cada uma e só difunde o
    // estado na última (mover 200 traços não manda o modelo inteiro 200 vezes).
    bool more_follow = false;
    // Protocolo 16, só em Add: posição na ordem de pintura (o pedaço de um corte fica junto do outro).
    uint32_t index = kLineworkTop;
    LineworkStroke stroke;
};

// H -> * (52). ESTADO COMPLETO do modelo da camada, na ordem de pintura, com ids DEFINITIVOS.
struct LineworkOpMsg {
    uint64_t seq = 0;
    uint16_t author = 0;
    uint32_t client_ref = 0;
    int32_t layer_id = -1;
    std::vector<LineworkStroke> strokes;
};

// Delta entre dois estados de um mesmo modelo (o que a UI fez numa transacao).
struct LineworkDelta {
    LineworkOpKind kind = LineworkOpKind::Add;
    uint32_t stroke_id = 0;
    LineworkStroke stroke;
    RectI dirty;   // area antes ∪ depois: o COMMIT precisa limpar tiles que ficaram vazios
    uint32_t index = kLineworkTop;   // só em Add
};

[[nodiscard]] Bytes Encode(const LineworkOpRequestMsg& m);
[[nodiscard]] Bytes Encode(const LineworkOpMsg& m);
[[nodiscard]] std::optional<LineworkOpRequestMsg> DecodeLineworkOpRequest(const Bytes& p);
[[nodiscard]] std::optional<LineworkOpMsg> DecodeLineworkOp(const Bytes& p);

// O estado não tem de caber num quadro: vai em pedaços, seguidos e na ordem, com a mensagem 52.
[[nodiscard]] std::vector<Bytes> SplitLineworkState(const Bytes& state);
// Junta os pedaços do outro lado.
class LineworkStateJoiner {
public:
    // false = pedaço incoerente ou estado grande demais. `whole` só vem com o último pedaço.
    [[nodiscard]] bool Add(const Bytes& part, std::optional<LineworkOpMsg>& whole);

private:
    Bytes gathered_;
};

// O modelo, já com o traço de `request` (Add ou Replace), fica em kMaxLineworkRequestStateBytes?
[[nodiscard]] bool LineworkStateFits(const LineworkModel& model, const LineworkOpRequestMsg& request) noexcept;

[[nodiscard]] std::vector<LineworkStroke> CaptureLinework(const LineworkModel& model);
[[nodiscard]] std::vector<LineworkDelta> DiffLinework(const std::vector<LineworkStroke>& before,
                                                      const std::vector<LineworkStroke>& after);
[[nodiscard]] bool SameLineworkStroke(const LineworkStroke& a, const LineworkStroke& b) noexcept;

// Aplica um delta no modelo SEM rasterizar (os tiles oficiais vem no COMMIT, seq maior).
// `force_id` (> 0) substitui o id do traco em Add. false = operacao incoerente.
[[nodiscard]] bool ApplyLineworkDelta(LineworkModel& model, const LineworkDelta& delta,
                                      uint32_t force_id = 0);
// Substitui o modelo inteiro pelo estado oficial (sem rasterizar).
[[nodiscard]] bool ReplaceLineworkModel(LineworkModel& model, std::vector<LineworkStroke> strokes);

} // namespace Draw::Coop
