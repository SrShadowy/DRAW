#pragma once

#include "brush_tile_stamper.hpp"
#include "color_mix.hpp"
#include "dab_capabilities.hpp"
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
    // Devolve aos ladrilhos, agora, tudo que foi carimbado desde o último Flush.
    virtual void Flush() = 0;
    // Fim de um passo do motor (um evento da caneta). O padrão põe os ladrilhos em dia. Um
    // acelerador que mantém a camada consigo durante o traço (camada residente, docs/GPU.md, "Camada residente")
    // não faz nada aqui: nesse caso quem mostra a tela lê a camada dele, e os ladrilhos só voltam a
    // valer depois de Flush (o motor chama no fim do traço; quem precisar deles antes também).
    virtual void StepEnded() { Flush(); }
    virtual void EndStroke() = 0;

    // O que este acelerador sabe fazer (dab_capabilities.hpp). O motor só oferece o traço cujos
    // requisitos estão todos aqui; o que não for declarado fica no processador.
    [[nodiscard]] virtual DabFeatures Capabilities() const noexcept = 0;
    // Aviso, só para diagnóstico: o traço que vai começar usa `missing`, que este acelerador não
    // declarou, e por isso nem foi oferecido.
    virtual void StrokeDeclined(DabFeatures /*missing*/) {}
};

} // namespace Draw
