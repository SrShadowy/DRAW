#pragma once

#include "big_endian_writer.hpp"
#include "psd_format.hpp"
#include "../core/canvas/canvas.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw {

// Um canal de 8 bits comprimido em PackBits (o RLE do PSD), linha a linha: o tamanho de cada
// linha comprimida (o PSD guarda a tabela antes dos dados) e os bytes.
struct PsdRleChannel {
    std::vector<uint32_t> row_sizes;
    std::vector<uint8_t> data;

    void AddRow(const uint8_t* row, size_t count);
    // Em 16 bits cada amostra vira dois bytes iguais (v * 257); `wide` é a linha de rascunho de quem chama.
    void AddRowAtDepth(const std::vector<uint8_t>& row, bool sixteen_bits, std::vector<uint8_t>& wide);
    // A tabela: 2 bytes por linha no PSD, 4 no PSB.
    void WriteRowTable(BigEndianWriter& out, PsdVariant variant) const;
};

// PackBits de uma linha, anexado a `out`: corridas de 3 ou mais bytes iguais viram (1 - n, valor);
// o resto vai literal, em blocos de até 128.
void PackBitsEncodeRow(const uint8_t* row, size_t count, std::vector<uint8_t>& out);

// A seção "Layer and Mask Information" inteira: registros de camada (pastas como no Photoshop:
// marcador de fim, filhas, registro da pasta), dados dos canais em PackBits e o bloco global de
// máscara vazio. Em 16 bits os canais vão em zip com previsão e as camadas ficam no bloco "Lr16", como o
// Photoshop faz. Falha (false) se o fluxo der erro ou algum tamanho passar do que o PSD guarda.
[[nodiscard]] bool WritePsdLayerSection(BigEndianWriter& out, const Canvas& canvas, PsdVariant variant,
                                        bool sixteen_bits);

} // namespace Draw
