#pragma once

#include "big_endian_writer.hpp"
#include "../core/canvas/canvas.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw {

// Um canal de 8 bits comprimido em PackBits (o RLE do PSD), linha a linha: o tamanho de cada
// linha comprimida (o PSD guarda a tabela antes dos dados) e os bytes.
struct PsdRleChannel {
    std::vector<uint16_t> row_sizes;
    std::vector<uint8_t> data;

    void AddRow(const uint8_t* row, size_t count);
    // Bytes no arquivo como canal de camada: compressão (2) + tabela (2 por linha) + dados.
    [[nodiscard]] uint64_t LayerChannelBytes() const noexcept;
    // Grava como canal de camada (com o cabeçalho de compressão).
    void WriteAsLayerChannel(BigEndianWriter& out) const;
};

// PackBits de uma linha, anexado a `out`: corridas de 3 ou mais bytes iguais viram (1 - n, valor);
// o resto vai literal, em blocos de até 128.
void PackBitsEncodeRow(const uint8_t* row, size_t count, std::vector<uint8_t>& out);

// A seção "Layer and Mask Information" inteira: registros de camada (pastas como no Photoshop:
// marcador de fim, filhas, registro da pasta), dados dos canais em PackBits e o bloco global de
// máscara vazio. Falha (false) se o fluxo der erro ou algum tamanho passar do que o PSD guarda.
[[nodiscard]] bool WritePsdLayerSection(BigEndianWriter& out, const Canvas& canvas);

} // namespace Draw
