#pragma once

#include <QImage>
#include <QSize>
#include <cstdint>
#include <unordered_map>
#include "../../core/base/types.hpp"
#include "../../core/canvas/view_state.hpp"

namespace Draw {

class Canvas;

// Cache da viewport em resolução de tela: fundo + papel + tiles já compostos,
// sem cursor e sem sobreposições.
//
// Motivo (medido): repintar os tiles sob o cursor custa 4,2–12,3 ms por evento
// (1600×1000, pincel de 5000 px, 8 camadas). Mover o cursor relendo este cache
// custa 0,2–0,8 ms e é exato pixel a pixel contra o repaint integral em todos os
// zooms testados.
//
// Contrato: o conteúdo só vale para o estado registrado em MarkBuilt(). Quem
// consulta compara o estado vivo com o registrado; não há invalidação por
// evento, então não existe caminho em que um pan/zoom esquecido deixe o cache
// velho — o próximo frame simplesmente reconstrói.
//
// A atualização do conteúdo é sempre integral. Recortar a região suja não serve:
// o rasterizador com antialiasing do Qt depende do recorte (1/255 no contorno do
// papel, até 7/255 em zoom fracionário) e o blit de ladrilho escalado depende da
// fase horizontal da translação (1/255 a partir de 16 px de deslocamento). Ver
// canvas_render_handler.cpp para as medições.
class CanvasViewportCache {
public:
    // Garante uma imagem do tamanho físico certo (lógico × dpr). Devolve true
    // quando a imagem foi (re)criada, o que descarta qualquer conteúdo anterior.
    bool EnsureImage(QSize logical_size, double dpr);

    // O conteúdo é válido para este estado exato?
    [[nodiscard]] bool Matches(const ViewState& view, QSize logical_size,
                               int32_t canvas_width, int32_t canvas_height,
                               Color32 paper_color) const noexcept;

    // Desenha o conteúdo do canvas na imagem inteira: pela placa de vídeo quando a opção BETA está
    // ligada e a vista ganha com ela (ver canvas_gpu_view.hpp), senão pelo QPainter de sempre.
    void Build(const std::unordered_map<uint64_t, QImage>& tile_cache, const Canvas& canvas,
               const ViewState& view, QSize logical_size);

    // Descarta o conteúdo sem tocar na imagem (evita realocar no próximo build).
    void Invalidate() noexcept { has_content_ = false; }

    void MarkBuilt(const ViewState& view, QSize logical_size,
                   int32_t canvas_width, int32_t canvas_height,
                   Color32 paper_color) noexcept;

    // O mesmo registro para um conteúdo que não está na imagem daqui, e sim na superfície da placa
    // (F64b). A imagem sai da memória: não é usada enquanto a superfície vale.
    void MarkBuiltElsewhere(const ViewState& view, QSize logical_size, int32_t canvas_width, int32_t canvas_height,
                            Color32 paper_color) noexcept;

    [[nodiscard]] bool HasContent() const noexcept { return has_content_; }
    [[nodiscard]] QImage& Image() noexcept { return image_; }
    [[nodiscard]] const QImage& Image() const noexcept { return image_; }

private:
    QImage image_;
    ViewState view_{};
    QSize logical_size_{};
    int32_t canvas_width_ = 0;
    int32_t canvas_height_ = 0;
    Color32 paper_color_{};
    double dpr_ = 1.0;
    bool has_content_ = false;
};

} // namespace Draw
