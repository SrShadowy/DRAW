#pragma once

#include "brush_tile_stamper.hpp"
#include "color_mix.hpp"
#include <vector>

namespace Draw {

class Canvas;

// Absorção do patch de mistura num carimbo (o que SmudgeMixPatch::Update recebe no caminho de sempre).
struct MixPatchAbsorb {
    Vec2 center;
    int32_t extent = 0;        // lado do patch em pixels
    double keep = 0;           // quanto do que o patch carregava fica (0 no primeiro carimbo do traço)
    ColorMixMode mode = ColorMixMode::Regular;
    Color32 load_color;        // tinta própria reposta no patch
    double load_amount = 0;    // [0, 1]; 0 = sem carga
};

// F64d (BETA): quem carimba no lugar do BrushTileStamper, fora do processador. O motor continua
// dono de tudo que não é a conta por pixel: onde cai cada carimbo, que ladrilhos ele toca, as
// cópias para o desfazer e o que ficou sujo. Quem implementa mantém a sua cópia da camada durante
// o traço e devolve os pixels aos ladrilhos em Flush; fora de Flush os ladrilhos podem estar
// atrasados em relação a ela.
//
// O resultado NÃO é igual, bit a bit, ao do processador (ponto flutuante de 32 bits, funções exatas
// no lugar das tabelas): por isso só entra por opção do usuário, e os testes exatos de pincel rodam
// sem acelerador.
class DabAccelerator {
public:
    virtual ~DabAccelerator() = default;

    // O traço que vai começar em `grid` (a camada alvo de `canvas`) vai inteiro por aqui? false =
    // o motor segue no caminho de sempre. Chamado uma vez por traço, antes do primeiro carimbo.
    [[nodiscard]] virtual bool BeginStroke(const BrushParams& params, const Canvas& canvas,
                                           SparseGrid& grid) = 0;
    // O patch de mistura absorve o que está sob a ponta ANTES de o carimbo pintar.
    virtual void AbsorbMixPatch(const MixPatchAbsorb& absorb) = 0;
    // Um carimbo. `work` são os ladrilhos que ele toca, já criados e já copiados para o desfazer.
    virtual void Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) = 0;
    // Devolve aos ladrilhos tudo que foi carimbado desde o último Flush.
    virtual void Flush() = 0;
    virtual void EndStroke() = 0;
};

} // namespace Draw
