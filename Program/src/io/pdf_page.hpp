#pragma once

#include <cstdint>

namespace Draw {

// Página do PDF exportado (F42c). Os valores vão para o disco: só cresce no fim.
enum class PdfPageSize : uint8_t { Drawing = 0, A5 = 1, A4 = 2, A3 = 3, Letter = 4 };
inline constexpr PdfPageSize kMaxPdfPageSize = PdfPageSize::Letter;

inline constexpr int kMaxPdfMarginMm = 50;

// Onde a imagem fica na página, em pontos (1/72 de polegada) multiplicados por `user_unit`.
struct PdfPageLayout {
    double page_width = 0;
    double page_height = 0;
    double x = 0;          // canto de baixo à esquerda da imagem
    double y = 0;
    double width = 0;
    double height = 0;
    int user_unit = 1;     // acima de 200 polegadas a página precisa de uma unidade maior
};

// Drawing: a página tem o tamanho da imagem na resolução `dpi`, mais a margem em volta. Folha com
// nome: deitada ou em pé como o desenho, a imagem inteira e centrada dentro da margem (`dpi` não conta).
[[nodiscard]] PdfPageLayout PlacePdfImage(PdfPageSize page, int margin_mm, int32_t width_px, int32_t height_px,
                                          double dpi) noexcept;

} // namespace Draw
