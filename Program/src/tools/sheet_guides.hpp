#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Draw {

// F41h/F41i — linhas-guia e margens da folha. Modelo puro, em px do canvas: referência na tela, que não
// muda pixels, histórico nem arquivo (I7).

enum class SheetAxis : uint8_t {
    Vertical = 0,   // linha em pé: a posição é um x
    Horizontal      // linha deitada: a posição é um y
};

enum class MarginUnit : uint8_t { Pixels = 0, Millimeters, Centimeters };
inline constexpr uint8_t kMarginUnitCount = 3;

// Maior medida aceita, em qualquer unidade.
inline constexpr double kMaxMarginValue = 100000;

// px por unidade no DPI dado.
[[nodiscard]] double MarginUnitPx(MarginUnit unit, double dpi) noexcept;

// As medidas ficam na unidade em que foram digitadas: mudar o tamanho ou o DPI da folha recalcula as linhas.
struct SheetMargins {
    MarginUnit unit = MarginUnit::Millimeters;
    double top = 0;
    double bottom = 0;
    double left = 0;
    double right = 0;
    double bleed = 0;   // sangria: da borda da folha à linha de corte. As margens contam do corte.

    [[nodiscard]] bool Empty() const noexcept {
        return top <= 0 && bottom <= 0 && left <= 0 && right <= 0 && bleed <= 0;
    }
    [[nodiscard]] bool Valid() const noexcept;
    bool operator==(const SheetMargins&) const = default;
};

// Modelo de margem com nome (de fábrica ou salvo pela pessoa).
struct MarginTemplate {
    std::string name;
    SheetMargins margins;
    bool operator==(const MarginTemplate&) const = default;
};

inline constexpr size_t kMaxMarginTemplates = 32;
inline constexpr size_t kMaxMarginTemplateNameBytes = 60;

// O que vale para o programa todo; guardado no settings.bin.
struct SheetGuideSettings {
    bool rulers = false;   // réguas nas bordas do canvas
    bool visible = true;
    bool snap = true;
    std::vector<MarginTemplate> templates;
    bool operator==(const SheetGuideSettings&) const = default;
};

struct SheetBox {
    double x0 = 0;
    double y0 = 0;
    double x1 = 0;
    double y1 = 0;
    [[nodiscard]] bool Empty() const noexcept { return x1 <= x0 || y1 <= y0; }
};

struct MarginLines {
    std::optional<SheetBox> cut;    // linha de corte, só com sangria
    std::optional<SheetBox> safe;   // área dentro das margens
};
[[nodiscard]] MarginLines MarginLinesOf(const SheetMargins& margins, int32_t width, int32_t height, double dpi);

struct SheetGuides {
    std::vector<double> vertical;
    std::vector<double> horizontal;
    SheetMargins margins;

    [[nodiscard]] std::vector<double>& Lines(SheetAxis axis) noexcept {
        return axis == SheetAxis::Vertical ? vertical : horizontal;
    }
    [[nodiscard]] const std::vector<double>& Lines(SheetAxis axis) const noexcept {
        return axis == SheetAxis::Vertical ? vertical : horizontal;
    }
    [[nodiscard]] bool Empty() const noexcept { return vertical.empty() && horizontal.empty() && margins.Empty(); }
};

// --- Encaixe ---

struct SnapLines {
    std::vector<double> x;
    std::vector<double> y;
    [[nodiscard]] bool Empty() const noexcept { return x.empty() && y.empty(); }
};
[[nodiscard]] SnapLines SnapLinesOf(const SheetGuides& guides, int32_t width, int32_t height, double dpi);

// Quanto somar a `value` para cair na linha mais próxima (0 = nenhuma a até `reach`).
[[nodiscard]] double SnapDelta(const std::vector<double>& lines, double value, double reach) noexcept;
[[nodiscard]] Vec2 SnapPoint(const SnapLines& lines, Vec2 point, double reach) noexcept;
// Quanto deslocar a caixa para uma borda ou o centro dela cair numa linha, por eixo.
[[nodiscard]] Vec2 SnapBoxDelta(const SnapLines& lines, const SheetBox& box, double reach) noexcept;

// --- A folha muda de tamanho ou de lado ---

struct SheetChange {
    double shift_x = 0;   // quanto o conteúdo andou
    double shift_y = 0;
    std::optional<CanvasOrientation> turn;
    int32_t old_width = 0;   // tamanho antes do giro ou espelho
    int32_t old_height = 0;
};
// As linhas seguem o desenho; as margens trocam de lado no giro e no espelho.
void ApplySheetChange(SheetGuides& guides, const SheetChange& change);
[[nodiscard]] SheetChange InverseOf(const SheetChange& change) noexcept;

} // namespace Draw
