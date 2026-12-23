#pragma once

#include <QImage>
#include <QTransform>
#include <QSize>
#include <cstdint>
#include <unordered_map>
#include "../gpu/gpu_status.hpp"
#include "../gpu/gpu_surface_target.hpp"
#include "../../core/canvas/view_state.hpp"

class QPainter;
class QRect;

namespace Draw {

class Canvas;

// BETA: a placa de vídeo desenha a vista do canvas (papel + ladrilhos já compostos): direto na
// superfície da janela, em qualquer zoom (F64b, canvas_gpu_surface.hpp), ou, sem superfície, no cache da
// vista em memória. Só a apresentação muda: os ladrilhos compostos, o documento, o histórico e a sala
// continuam vindo do motor, então nada do que é gravado depende da placa.
//
// Motivo (medido em 2026-12-21, folha 3840×2160, sonda view_bench_probe): montar a vista pelo
// QPainter custa 6–9 ms com a folha inteira na janela e 5–26 ms com a vista girada (janela de
// 1920×1080 a 3840×2160). Em 100% sem giro o caminho de sempre já é uma cópia (0,3–4 ms) e ganha
// da placa quando ela paga a leitura de volta da imagem; por isso, sem superfície, WantsGpu só aceita zoom abaixo de 100%
// e vista girada.
//
// Limites: papel transparente e vista em preto e branco ficam no caminho de sempre; a imagem não é
// idêntica pixel a pixel à do QPainter (filtro de escala diferente); sem OpenGL de mesa recente, ou se a
// placa falhar uma vez, a sessão inteira volta ao caminho de sempre.
class CanvasGpuView {
public:
    using TileCache = std::unordered_map<uint64_t, QImage>;

    // Variável de ambiente que força a opção ligada (qualquer inteiro diferente de zero), sem
    // tocar nas preferências. Lida uma vez por processo.
    static constexpr const char* kForceEnvironmentVariable = Gpu::kViewEnvironmentVariable;

    // Liga/desliga para o processo inteiro (preferência do usuário; desligado de fábrica).
    static void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] static bool IsEnabled() noexcept;

    // A vista ganha com a placa? (ligada, zoom abaixo de 100% ou girada, papel opaco, em cores.)
    [[nodiscard]] static bool WantsGpu(const ViewState& view, const Canvas& canvas) noexcept;

    // Regras de documento/vista comuns à vista pela placa e à camada residente (preto e branco ou
    // papel transparente): motivo para ficar no processador, ou nullptr se a placa pode entrar.
    [[nodiscard]] static const char* WhyDocumentNotGpu(const ViewState& view, const Canvas& canvas) noexcept;

    // De pixels da folha para pixels lógicos da janela: a mesma transformação de
    // PaintCanvasContent. Com `device_pixel_ratio` 1 e a vista só deslocada (100%, sem giro), o
    // deslocamento é arredondado para pixel inteiro, como o caminho de sempre faz; 0 = sem arredondar.
    [[nodiscard]] static QTransform SheetToWindow(const ViewState& view, const Canvas& canvas, QSize logical_size,
                                                  double device_pixel_ratio = 0);

    // Monta em `image` (o cache da vista, tamanho físico com devicePixelRatio) o conteúdo do
    // canvas: pela placa quando WantsGpu e ela responde, senão pelo QPainter de sempre.
    static void BuildViewportImage(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                   const ViewState& view, QSize logical_size);

    // O mesmo conteúdo direto em `painter` (o widget, durante o traço), só no trecho `screen_rect`.
    // Com a placa no comando da vista, a repintura do traço também sai dela: senão o trecho
    // repintado pelo QPainter ficaria com filtro diferente do resto da tela.
    static void PaintContent(QPainter& painter, const TileCache& tiles, const Canvas& canvas,
                             const ViewState& view, QSize logical_size, const QRect& screen_rect);

    // F64b: o mesmo conteúdo direto na superfície da janela (canvas_gpu_surface.hpp), em qualquer zoom,
    // sem voltar para a memória e sem o contorno da folha (vai com as sobreposições, na transformação
    // SheetToWindow com o `device_pixel_ratio`). false = não desenhou; o motivo fica no estado da vista.
    [[nodiscard]] static bool PaintSurface(const Gpu::SurfaceTarget& surface, const TileCache& tiles,
                                           const Canvas& canvas, const ViewState& view, QSize logical_size,
                                           double device_pixel_ratio, const QRect& screen_rect);
    // Trecho lógico da janela em pixels físicos de um quadro de `physical_size`.
    [[nodiscard]] static QRect PhysicalRect(const QRect& logical, double device_pixel_ratio, QSize physical_size);

    // Só a placa, sem olhar a preferência. false = não desenhou nada (sem OpenGL, ladrilho de
    // formato inesperado, ladrilhos visíveis demais): `image` fica como estava.
    [[nodiscard]] static bool RenderWithGpu(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                            const ViewState& view, QSize logical_size);
};

} // namespace Draw
