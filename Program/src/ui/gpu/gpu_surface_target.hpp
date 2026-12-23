#pragma once

#include <QSize>
#include <cstdint>

namespace Draw::Gpu {

// A superfície da janela em que a placa desenha direto (F64b): a textura do widget de OpenGL do
// canvas (CanvasGpuSurface), vista do contexto do DRAW. A linha 0 da textura é a de BAIXO da janela.
struct SurfaceTarget {
    uint32_t texture = 0;
    QSize size;                // pixels físicos
    uint64_t generation = 0;   // muda quando a textura é recriada (o nome dela pode se repetir)
};

} // namespace Draw::Gpu
