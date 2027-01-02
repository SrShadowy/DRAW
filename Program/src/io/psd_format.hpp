#pragma once

#include <cstddef>
#include <cstdint>

namespace Draw {

// Constantes do formato PSD que o leitor e o gravador dividem.

// O PSB ("documento grande") é o PSD com lados maiores e vários campos de tamanho mais largos. O valor é
// a versão no cabeçalho.
enum class PsdVariant : uint16_t { Psd = 1, Psb = 2 };

inline constexpr size_t kPsdHeaderBytes = 26;
inline constexpr size_t kPsdMaxDimensionPx = 30000;   // maior lado do PSD; acima disso, só o PSB
inline constexpr size_t kPsbMaxDimensionPx = 300000;
[[nodiscard]] constexpr size_t PsdMaxDimension(PsdVariant variant) noexcept {
    return variant == PsdVariant::Psb ? kPsbMaxDimensionPx : kPsdMaxDimensionPx;
}
// Campos que crescem no PSB: seções de camadas, canais e alguns blocos; e a tabela de linhas do PackBits.
[[nodiscard]] constexpr size_t PsdLengthBytes(PsdVariant variant) noexcept {
    return variant == PsdVariant::Psb ? sizeof(uint64_t) : sizeof(uint32_t);
}
[[nodiscard]] constexpr size_t PsdRowCountBytes(PsdVariant variant) noexcept {
    return variant == PsdVariant::Psb ? sizeof(uint32_t) : sizeof(uint16_t);
}
inline constexpr uint16_t kPsdMaxChannels = 56;   // da especificação, contando os canais extras

// Recurso de imagem "ResolutionInfo": DPI em ponto fixo 16.16.
inline constexpr uint16_t kPsdResourceResolution = 0x03ED;
inline constexpr double kPsdDpiFixedScale = 65536;

// Bits do byte de flags do registro de camada.
// Bit do byte de flags da máscara de camada.
inline constexpr uint8_t kPsdMaskFlagDisabled = 0x02;

inline constexpr uint8_t kPsdFlagTransparencyProtected = 0x01;
inline constexpr uint8_t kPsdFlagHidden = 0x02;
inline constexpr uint8_t kPsdFlagBit4Valid = 0x08;        // o bit seguinte tem significado
inline constexpr uint8_t kPsdFlagPixelsIrrelevant = 0x10;  // pasta e marcador de fim de pasta

} // namespace Draw
