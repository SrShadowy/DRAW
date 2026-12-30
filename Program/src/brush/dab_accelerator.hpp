#pragma once

#include "brush_tile_stamper.hpp"
#include "color_mix.hpp"
#include "dab_capabilities.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace Draw {

class Canvas;
class Layer;
class Selection;

// Resposta do acelerador para um traço: vazio = aceita; `missing` diz quais recursos faltam (e
// o motivo deles é FirstFeatureName) ou `reason` explica uma recusa que a lista de recursos não
// expressa (combinação de modo, memória, textura, thread...).
struct StrokeAssessment {
    DabFeatures missing = 0;
    std::string reason;

    [[nodiscard]] bool Accepted() const noexcept { return missing == 0 && reason.empty(); }
};

// Absorção do patch de mistura num carimbo (o que SmudgeMixPatch::Update recebe no caminho de sempre).
struct MixPatchAbsorb {
    Vec2 center;
    int32_t extent = 0;        // lado do patch em pixels
    double keep = 0;           // quanto do que o patch carregava fica (0 no primeiro carimbo do traço)
    ColorMixMode mode = ColorMixMode::Regular;
    Color32 load_color;        // tinta própria reposta no patch
    double load_amount = 0;    // [0, 1]; 0 = sem carga
    // Mistura dentro da ponta, feita DEPOIS da absorção (SmudgeMixPatch::MixAcrossTip): cada célula
    // vai `tip_mix` [0, 1] em direção à cor média do que o carimbo de raio `tip_radius` carrega.
    double tip_radius = 0;
    double tip_mix = 0;        // 0 = sem mistura neste carimbo
    // Dedo sem mistura (o que SmudgeAccumulator faz): o patch guarda a cor pré-multiplicada pelo
    // alfa, em sRGB, sem espaço de mistura, sem tinta própria e sem mistura dentro da ponta.
    bool plain = false;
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
    // `selection` é onde o traço pode escrever (a seleção do canvas ou a área do F65) e vale até EndStroke.
    [[nodiscard]] virtual bool BeginStroke(const BrushParams& params, const Canvas& canvas,
                                           const Selection& selection, SparseGrid& grid) = 0;
    // O patch de mistura absorve o que está sob a ponta ANTES de o carimbo pintar.
    virtual void AbsorbMixPatch(const MixPatchAbsorb& absorb) = 0;
    // Um carimbo. `work` são os ladrilhos que ele toca, já criados e já copiados para o desfazer.
    virtual void Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) = 0;
    // A cor de um pixel da camada como está AGORA, com tudo que já foi carimbado (transparente fora
    // da folha). O Pincel e a Aquarela leem a tela sob a ponta a cada carimbo, e os ladrilhos podem
    // estar atrasados. É uma ida e volta à placa: o motor só chama quando o modo pede.
    [[nodiscard]] virtual Color32 ReadPixel(int32_t x, int32_t y) = 0;
    // Devolve aos ladrilhos, agora, tudo que foi carimbado desde o último Flush.
    virtual void Flush() = 0;
    // O acelerador está adiando a volta dos pixels aos ladrilhos (camada residente, docs/GPU.md,
    // "Camada residente")? Enquanto for verdade, os ladrilhos da camada alvo podem estar atrasados; quem for
    // lê-los no meio do traço chama BrushEngine::FlushAcceleratedPixels() antes. O motor usa isto
    // para decidir o fim de passo e expõe a mesma pergunta em BrushEngine::TilesDeferred().
    [[nodiscard]] virtual bool DefersTileWriteback() const noexcept { return false; }
    // Fim de um passo do motor (um evento da caneta). O motor só chama quando a escrita não é
    // adiada; o padrão põe os ladrilhos em dia.
    virtual void StepEnded() { Flush(); }
    virtual void EndStroke() = 0;

    // O que este acelerador sabe fazer sem combinações (dab_capabilities.hpp). Para decidir um
    // traço use AssessStroke (combinações, memória, thread, etc); a lista sozinha é só o padrão
    // do AssessStroke para aceleradores simples.
    [[nodiscard]] virtual DabFeatures Capabilities() const noexcept = 0;
    // A decisão única sobre um traço: vazio = aceita agora; `missing`/`reason` = motivo.
    [[nodiscard]] virtual StrokeAssessment AssessStroke(const BrushParams& params, const Canvas& canvas,
                                                       const Layer& layer, bool paints_mask,
                                                       DabFeatures context) const {
        StrokeAssessment result;
        const DabFeatures needs = StrokeRequirements(params, canvas, layer, paints_mask, context);
        result.missing = needs & ~Capabilities();
        if (result.missing != 0) {
            result.reason = FirstFeatureName(result.missing);
        }
        return result;
    }
    // Aviso, só para diagnóstico: o traço não foi aceito por este acelerador. O motivo já saiu de
    // AssessStroke (recurso faltando ou recusa de combinação/limite).
    virtual void StrokeDeclined(DabFeatures /*missing*/, std::string_view /*reason*/) {}
};

} // namespace Draw
