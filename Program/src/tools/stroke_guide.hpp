#pragma once

#include "../core/base/types.hpp"
#include "guide_path.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Draw {

// F41c/F41d/F41g — guia do traço: réguas retas, em elipse e em curva, quantas a pessoa quiser, e grade de perspectiva de 1, 2 e 3
// pontos de fuga.
// Modelo puro, sem Qt. A guia é da vista (I7): não entra no documento, no histórico nem no coop.
// O encaixe acontece ANTES do motor de pincel (I8): o ponto já encaixado é o que vira StrokePoint,
// então o motor, a gravação de replay e o coop recebem os mesmos pontos.

// O valor numérico aparece no painel (dado do combo); só acrescentar no fim.
enum class GuideKind : uint8_t {
    Off = 0,
    Ruler,          // régua reta: o traço corre paralelo à régua, a partir de onde começou
    Perspective1,   // um ponto de fuga + horizontal e vertical
    Perspective2,   // dois pontos de fuga + perpendicular ao horizonte
    Perspective3,   // três pontos de fuga
    RulerOnLine,    // régua livre: o traço corre SOBRE a régua, onde ela foi posta
    Ellipse,        // o traço corre sobre a elipse
    Curve           // o traço corre sobre uma curva que passa pelos nós
};
inline constexpr size_t kGuideKindCount = 8;
inline constexpr size_t kMaxVanishingPoints = 3;
// Um traço escolhe entre, no máximo, três direções (ver DirectionsFrom).
inline constexpr size_t kMaxGuideDirections = 3;

// Régua mais curta que isto (px de canvas) não define direção e é descartada.
inline constexpr double kMinRulerLengthPx = 2.0;
// Passo do ângulo da régua com Shift, em graus.
inline constexpr double kRulerAngleStepDeg = 15.0;

[[nodiscard]] constexpr bool IsStraightRuler(GuideKind kind) noexcept {
    return kind == GuideKind::Ruler || kind == GuideKind::RulerOnLine;
}
[[nodiscard]] constexpr bool IsRuler(GuideKind kind) noexcept {
    return IsStraightRuler(kind) || kind == GuideKind::Ellipse || kind == GuideKind::Curve;
}

// Uma régua desenhada. Cada tipo usa a sua parte.
struct GuideRuler {
    GuideKind kind = GuideKind::Ruler;
    Vec2 a{};   // as pontas da reta
    Vec2 b{};
    GuideEllipse ellipse{};
    std::vector<Vec2> curve_nodes{};

    // O caminho da elipse ou da curva; vazio na reta.
    [[nodiscard]] GuidePath Path() const;
    // De `p` até a régua como ela aparece na tela: a reta atravessa a folha inteira.
    [[nodiscard]] double DistanceTo(Vec2 p) const;
};

struct StrokeGuide {
    // Off e as perspectivas valem sozinhas. Num tipo de régua valem todas as réguas desenhadas, de
    // qualquer tipo, e este é o da escolhida: o que o painel mostra e o da próxima a desenhar.
    GuideKind kind = GuideKind::Off;
    std::vector<GuideRuler> rulers;
    std::optional<size_t> selected;   // em `rulers`; vazio = nenhuma escolhida

    // Pontos de fuga em px de canvas (podem ficar fora da folha). Valem os N primeiros do tipo
    // para o qual foram posicionados (`vanishing_kind`).
    GuideKind vanishing_kind = GuideKind::Off;
    std::array<Vec2, kMaxVanishingPoints> vanishing{};

    // Quantos pontos de fuga o tipo atual usa (0 fora da perspectiva).
    [[nodiscard]] size_t VanishingCount() const noexcept;
    // Há geometria para encaixar um traço (alguma régua desenhada, ou perspectiva posicionada).
    [[nodiscard]] bool Snaps() const noexcept;
    // O tipo pede uma régua que ainda não foi desenhada.
    [[nodiscard]] bool AwaitsRuler() const noexcept;
    [[nodiscard]] const GuideRuler* Selected() const noexcept;
    // A régua que prende um traço começado em `start`: a mais próxima. nullptr sem régua valendo.
    [[nodiscard]] const GuideRuler* RulerFor(Vec2 start) const;

    // Troca o tipo, como no painel. Entre régua reta e livre, a escolhida muda junto; nos outros
    // casos nenhuma muda, e a escolhida passa a ser a última desenhada do tipo novo, se houver.
    void ChooseKind(GuideKind next);
    // Acrescenta uma régua e a escolhe.
    void Add(GuideRuler ruler);
    void Select(size_t index);
    // Tira uma régua; a última que sobrar fica escolhida.
    void Remove(size_t index);
    void RemoveAll() noexcept;
};

[[nodiscard]] size_t VanishingCountOf(GuideKind kind) noexcept;

// Posição de fábrica dos pontos de fuga de `kind` numa folha de `width` x `height`: um ponto no
// centro; dois no horizonte, um de cada lado e fora da folha; três = os dois mais um acima.
void PlaceDefaultVanishingPoints(StrokeGuide& guide, GuideKind kind, int32_t width, int32_t height) noexcept;

// Direções (vetores unitários) em que um traço que começa em `origin` pode correr.
struct GuideDirections {
    std::array<Vec2, kMaxGuideDirections> dirs{};
    size_t count = 0;
};
[[nodiscard]] GuideDirections DirectionsFrom(const StrokeGuide& guide, Vec2 origin);

// `b` girado em torno de `a` para o múltiplo de `step_deg` mais próximo, mantendo a distância.
[[nodiscard]] Vec2 SnapRulerAngle(Vec2 a, Vec2 b, double step_deg) noexcept;

// Encaixe de UM traço. Com réguas, vale a mais próxima do primeiro ponto, até o traço acabar.
// O traço fica preso a uma reta: a que passa pelo primeiro ponto ou, na régua
// livre, a própria régua (o primeiro ponto é levado para cima dela). Com mais de uma direção
// possível, ela é decidida quando o ponteiro se afasta `decide_distance` (px de canvas) do começo —
// até lá o traço espera no ponto inicial — e não muda mais até o traço acabar.
// Na elipse e na curva o traço anda pelo caminho, a partir do lugar dele mais perto do começo.
class GuideSnap {
public:
    void Begin(const StrokeGuide& guide, Vec2 start, double decide_distance);
    // Ponto encaixado para o ponto cru `raw` (devolve `raw` se não há encaixe em andamento).
    [[nodiscard]] Vec2 Apply(Vec2 raw);
    void End() noexcept { active_ = false; }

    [[nodiscard]] bool Active() const noexcept { return active_; }
    // Onde o traço começa de fato: o primeiro ponto, ou o lugar dele em cima da régua.
    [[nodiscard]] Vec2 Origin() const noexcept { return origin_; }
    // O traço em andamento segue uma elipse ou uma curva.
    [[nodiscard]] bool OnPath() const noexcept { return active_ && !path_.Empty(); }
    // Por onde o último Apply passou no caminho antes de chegar ao ponto devolvido. Na reta, vazio.
    [[nodiscard]] const std::vector<Vec2>& Passed() const noexcept { return passed_; }

private:
    [[nodiscard]] Vec2 WalkPath(Vec2 raw);

    GuidePath path_;
    double along_{};               // onde o traço está no caminho
    std::vector<Vec2> passed_;
    GuideDirections directions_;
    Vec2 origin_;
    Vec2 direction_;
    double decide_distance_{};
    bool active_ = false;
    bool decided_ = false;
};

} // namespace Draw
