#pragma once

#include <cstddef>
#include <cstdint>

namespace Draw {

// Constantes do formato PSD (versão 1) que o leitor e o gravador dividem.

inline constexpr uint16_t kPsdVersion1 = 1;
inline constexpr size_t kPsdHeaderBytes = 26;
// Maior lado do PSD versão 1; acima disso só o PSB (versão 2), que o DRAW não lê nem grava.
inline constexpr size_t kPsdMaxDimensionPx = 30000;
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
