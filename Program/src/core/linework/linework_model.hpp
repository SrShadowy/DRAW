#pragma once

#include "../base/types.hpp"
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace Draw {

// Limites e padrões do traço vetorial (Linework, SAI 2 §16)
inline constexpr float kLineworkMinPressure = 0;
inline constexpr float kLineworkMaxPressure = 2;
inline constexpr float kLineworkDefaultPressure = 1;
inline constexpr float kLineworkDefaultWeightPx = 2;
// Limites de entrada: mantêm as conversões para int32 do rasterizador sempre definidas.
inline constexpr double kLineworkMaxAbsCoordinatePx = 1 << 24;
inline constexpr double kLineworkMaxAbsTangentPx = 2 * kLineworkMaxAbsCoordinatePx;
inline constexpr float kLineworkMaxWeightPx = 1 << 12;

// Ponto de controle editável. A curva passa exatamente por ele (Catmull-Rom).
struct ControlNode {
    Vec2 position{0, 0};
    float pressure = kLineworkDefaultPressure;   // multiplicador de espessura [0, 2]
    float weight = kLineworkDefaultWeightPx;     // espessura base em pixels
    Color32 color = Color32::Black();
    // Direção e velocidade da curva ao chegar no nó e ao sair dele (derivada, com o segmento valendo 1).
    // Vazias, saem dos nós vizinhos. O corte e o nó posto no meio da linha as fixam, para a forma não mudar.
    std::optional<Vec2> tangent_in;
    std::optional<Vec2> tangent_out;
};

[[nodiscard]] bool SameNode(const ControlNode& a, const ControlNode& b) noexcept;

// Leva o nó para `map(posição)`; as direções fixas acompanham.
void MapNode(ControlNode& node, const std::function<Vec2(Vec2)>& map);

// Espessura efetiva (diâmetro em pixels) de um nó, com pressão já limitada ao intervalo válido.
[[nodiscard]] float EffectiveWidth(const ControlNode& node) noexcept;

// Como a curva passa pelos nós: Smooth = Catmull-Rom (Pen, Curve); Linear = retas entre nós (Line).
enum class LineworkInterpolation : uint8_t {
    Smooth = 0,
    Linear
};

using LineworkStrokeId = uint32_t;
inline constexpr LineworkStrokeId kInvalidStrokeId = 0;
// Teto do contador monotônico: deixa folga para o arquivo não poder gravar 0xFFFFFFFF
// (id+1 enrolaria para 0 == kInvalidStrokeId e quebraria I1 "nunca reusa").
inline constexpr LineworkStrokeId kLineworkMaxStrokeId = 0xFFFFFF00u;

// Posição "por cima de todos" na ordem de pintura.
inline constexpr size_t kLineworkTopIndex = std::numeric_limits<size_t>::max();

struct LineworkStroke {
    LineworkStrokeId id = kInvalidStrokeId;
    std::vector<ControlNode> nodes;
    bool is_closed = false;
    LineworkInterpolation interpolation = LineworkInterpolation::Smooth;
    RectI bounds;   // pixels possivelmente cobertos (curva amostrada + meia espessura + borda AA)
};

// Traço aceitável pelo modelo: ao menos 1 nó, campos finitos,
// |posição| <= kLineworkMaxAbsCoordinatePx, espessura em [0, kLineworkMaxWeightPx].
[[nodiscard]] bool IsValidStroke(const LineworkStroke& stroke) noexcept;

// Retângulo de pixels que o traço pode tocar. Recalcular sempre que nós mudarem.
[[nodiscard]] RectI ComputeStrokeBounds(const LineworkStroke& stroke);

// Coleção ordenada de traços de uma camada Linework. A ordem é a ordem de pintura.
class LineworkModel {
public:
    // Insere no topo e devolve o id novo (monotônico, nunca reusado). Bounds são recalculados.
    // Traço inválido (IsValidStroke falso) é recusado com kInvalidStrokeId.
    // `index`: posição na ordem de pintura; o padrão é o topo.
    LineworkStrokeId AddStroke(LineworkStroke stroke, size_t index = kLineworkTopIndex);

    // Remove o traço; devolve a área que precisa ser rasterizada de novo.
    std::optional<RectI> RemoveStroke(LineworkStrokeId id);

    // Troca nós/flags de um traço existente mantendo id e posição; devolve área antiga ∪ nova.
    // Id inexistente ou traço inválido: nullopt, modelo inalterado.
    std::optional<RectI> ReplaceStroke(LineworkStrokeId id, LineworkStroke updated);

    // Restauração (undo/redo): reinsere um traço que JÁ tem id na posição `index` da ordem de pintura
    // (limitada ao fim). Recusa id inválido, id já presente ou traço inválido. Nunca faz next_id recuar.
    bool InsertStroke(LineworkStroke stroke, size_t index);

    // Troca todos os traços de uma vez, com os ids que trazem (o estado oficial da sala). Traço
    // inválido ou id repetido: false, modelo inalterado. Nunca faz next_id recuar.
    bool Assign(std::vector<LineworkStroke> strokes);

    [[nodiscard]] std::optional<size_t> IndexOfStroke(LineworkStrokeId id) const noexcept;
    [[nodiscard]] const LineworkStroke* FindStroke(LineworkStrokeId id) const noexcept;
    [[nodiscard]] const std::vector<LineworkStroke>& Strokes() const noexcept { return strokes_; }
    [[nodiscard]] bool Empty() const noexcept { return strokes_.empty(); }
    [[nodiscard]] LineworkStrokeId NextId() const noexcept { return next_id_; }

    // Uso exclusivo do leitor de arquivo: restaura o contador salvo. Nunca faz recuar (a soma
    // acontece depois de todos os InsertStroke, que já elevam next_id_ até max(id) + 1).
    void EnsureNextIdAtLeast(LineworkStrokeId id) noexcept;

    // Traduz todos os nós (Crop/Resize) e recalcula os bounds. Coordenadas continuam finitas.
    void Translate(double dx, double dy);

    // Leva cada nó para `map(posição)` (giro/espelho do documento, F51) e recalcula os bounds.
    void MapPositions(const std::function<Vec2(Vec2)>& map);

    // Memória REAL ocupada, incluindo capacity() dos vetores (nao so size()): usado pelo
    // orcamento do historico e pelo CropCanvasData::Bytes().
    [[nodiscard]] size_t Bytes() const noexcept;

    // União dos bounds de todos os traços (vazio se não houver traços).
    [[nodiscard]] RectI TotalBounds() const noexcept;

private:
    [[nodiscard]] size_t IndexOf(LineworkStrokeId id) const noexcept;

    std::vector<LineworkStroke> strokes_;
    LineworkStrokeId next_id_ = kInvalidStrokeId + 1;
};

// União de retângulos tratando vazio como elemento neutro.
[[nodiscard]] RectI UnionRect(const RectI& a, const RectI& b) noexcept;

} // namespace Draw
