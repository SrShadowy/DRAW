#pragma once

#include "../../core/canvas/view_state.hpp"
#include "../../render/layer_sandwich.hpp"
#include <QtGui/qtguiglobal.h>
#include <QRect>
#include <QSize>
#include <cstdint>
#include <memory>
#include <unordered_map>

class QPainter;

namespace Draw {

class Canvas;
class Layer;
namespace Gpu {
class Context;
struct TileRegion;
struct SurfaceTarget;
}

// Camada residente (docs/GPU.md, "Camada residente"): durante um traço acelerado a camada riscada fica só na placa
// e a tela mostra a região riscada a partir dela, sem esperar os pixels voltarem aos ladrilhos.
// Para cada ladrilho riscado a placa compõe "papel ⊕ camadas de baixo ⊕ camada riscada ⊕ camadas
// de cima" (render/layer_sandwich.hpp) e só os pixels da JANELA voltam para a memória. Com máscara,
// recorte, cor de camada ou modo de mesclagem, a conta é a de gpu_stack_shader.hpp.
//
// O que está embaixo e em cima não muda durante o traço: é composto pelo compositor de sempre uma
// vez por ladrilho, na primeira vez que ele aparece, e enviado como textura.
class GpuStrokeView {
public:
    GpuStrokeView();
    ~GpuStrokeView();

    // Por que este traço NÃO pode ficar residente, ou nullptr se pode.
    [[nodiscard]] static const char* WhyNot(const Canvas& canvas, const Layer& layer, const ViewState& view);

    // Compila os programas da pilha simples (tudo em Normal), para o 1º traço não esperar por eles.
    void WarmUp(Gpu::Context& context);

    // Começo de um traço residente em `layer`. false = a placa recusou (o traço segue não residente).
    // `held_bytes`: a memória de vídeo que o DRAW já segura. A pilha com mesclagem pode pedir várias
    // texturas por ladrilho: se a folha inteira não couber no teto, o traço não fica residente.
    [[nodiscard]] bool Begin(const Canvas& canvas, const Layer& layer, uint64_t held_bytes);
    void End();

    // A camada riscada como a placa a tem agora: textura do tamanho da folha e os ladrilhos em que
    // ela está à frente dos ladrilhos da memória.
    struct ResidentLayer {
        uint32_t texture = 0;
        int32_t sheet_w = 0;
        int32_t sheet_h = 0;
        const std::unordered_map<uint64_t, Gpu::TileRegion>* ahead = nullptr;
    };

    // Pinta por cima de `painter` (o widget, sem transformação; o conteúdo de sempre já está lá) os
    // ladrilhos riscados que aparecem em `screen_rect`. false = não pintou (a tela fica atrasada
    // naquele trecho até o fim do traço).
    bool PaintOver(QPainter& painter, const Canvas& canvas, const ViewState& view, QSize logical_size,
                   const QRect& screen_rect, const ResidentLayer& resident);

    // F64b: os mesmos ladrilhos direto na superfície da janela, sem voltar para a memória. O contorno
    // da folha fica com as sobreposições.
    bool PaintOnSurface(const Gpu::SurfaceTarget& surface, const Canvas& canvas, const ViewState& view,
                        QSize logical_size, double device_pixel_ratio, const QRect& screen_rect,
                        const ResidentLayer& resident);

    // Memória de vídeo que a vista residente segura agora (alvo e texturas de baixo/cima; estas
    // crescem com os ladrilhos tocados durante o traço), em bytes.
    [[nodiscard]] uint64_t TextureBytes() const noexcept;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace Draw
