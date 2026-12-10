#pragma once

#include <cstdint>

namespace Draw {

// Helper para compilar identificadores FourCC em Little-Endian (nativo x86/x64)
constexpr uint32_t MakeFourCC(char a, char b, char c, char d) noexcept {
    return static_cast<uint32_t>(static_cast<uint8_t>(a)) |
          (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8) |
          (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16) |
          (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24);
}

// Tabela de FourCCs do Paint Tool SAI 2 confirmados a partir dos arquivos de exemplo
namespace FourCC {
    constexpr uint32_t INTG = MakeFourCC('i', 'n', 't', 'g'); // Integridade e Hash
    constexpr uint32_t THUM = MakeFourCC('t', 'h', 'u', 'm'); // Miniatura / Thumbnail
    constexpr uint32_t LAYR = MakeFourCC('l', 'a', 'y', 'r'); // Cabecalho de Camada
    constexpr uint32_t LPIX = MakeFourCC('l', 'p', 'i', 'x'); // Ladrilhos DPCM
    constexpr uint32_t FPIX = MakeFourCC('f', 'p', 'i', 'x'); // Ladrilhos legados
    constexpr uint32_t DPCM = MakeFourCC('d', 'p', 'c', 'm'); // Assinatura de compressao DPCM
    constexpr uint32_t NAME = MakeFourCC('n', 'a', 'm', 'e'); // Sub-bloco de nome UTF-16
    constexpr uint32_t NORM = MakeFourCC('n', 'o', 'r', 'm'); // Modo normal
    constexpr uint32_t MULT = MakeFourCC('m', 'u', 'l', 't'); // Multiplicar
    constexpr uint32_t SCRN = MakeFourCC('s', 'c', 'r', 'n'); // Divisão de Tela
    constexpr uint32_t OVER = MakeFourCC('o', 'v', 'e', 'r'); // Sobreposição
    constexpr uint32_t LUMI = MakeFourCC('l', 'u', 'm', 'i'); // Luminosidade / Brilho
    constexpr uint32_t SHAD = MakeFourCC('s', 'h', 'a', 'd'); // Sombra
    constexpr uint32_t MPIX = MakeFourCC('m', 'p', 'i', 'x'); // Mascara de Pixels
    constexpr uint32_t MASK = MakeFourCC('m', 'a', 's', 'k'); // Configuracoes de Mascara
    constexpr uint32_t HIST = MakeFourCC('h', 'i', 's', 't'); // Historico
    constexpr uint32_t SYMM = MakeFourCC('s', 'y', 'm', 'm'); // Regua de Simetria
    constexpr uint32_t PERS = MakeFourCC('p', 'e', 'r', 's'); // Reguas de Perspectiva
    constexpr uint32_t GRID = MakeFourCC('g', 'r', 'i', 'd'); // Configuracoes de Grade
}

// Tags TIFF do formato legado .SAI 1.0
namespace Sai1Tags {
    constexpr uint16_t MAGIC_LITTLE_ENDIAN = 0x4949; // 'II'
    constexpr uint16_t TIFF_VERSION = 42;            // 0x002A
    constexpr uint16_t TAG_SOFTWARE = 305;           // 'PaintTool SAI 1.0'
    constexpr uint16_t TAG_CANVAS_INFO = 37724;      // Resolucao / Dimensoes
    constexpr uint16_t TAG_LAYER_TREE = 37725;       // Estrutura de Camadas
    constexpr uint16_t TAG_PIXEL_DATA = 37726;       // Fluxos comprimidos
}

} // namespace Draw
