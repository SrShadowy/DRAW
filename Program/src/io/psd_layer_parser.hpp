#pragma once

#include "../core/canvas/canvas.hpp"
#include "big_endian_cursor.hpp"
#include "psd_format.hpp"
#include "../core/effects/border_effect.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Draw {

inline constexpr uint8_t kPsdMaxAlpha = 255;
inline constexpr uint32_t kLsctOpenFolder = 1;
inline constexpr uint32_t kLsctClosedFolder = 2;
inline constexpr uint32_t kLsctBoundingDivider = 3;
inline constexpr int16_t kPsdChannelAlpha = -1;
inline constexpr int16_t kPsdChannelMask = -2;
inline constexpr size_t kPsdIndexedPaletteBytes = 768;

struct PsdChannelRef {
    int16_t id = 0;
    uint64_t data_length = 0;
};

struct PsdLayerRecord {
    int32_t top = 0;
    int32_t left = 0;
    int32_t bottom = 0;
    int32_t right = 0;
    std::vector<PsdChannelRef> channels;
    std::string blend_key;       // a chave do arquivo ("norm", "pass"); a da pasta vem do "lsct"
    uint8_t opacity = kPsdMaxAlpha;
    // Opacidade de preenchimento (bloco "iOpa"). O SAI grava a opacidade da camada aqui e deixa a
    // de cima em 100%; o DRAW tem uma só, o produto das duas.
    uint8_t fill_opacity = kPsdMaxAlpha;
    bool clipping = false;
    bool visible = true;
    bool lock_transparency = false;
    bool has_mask = false;
    bool mask_disabled = false;
    int32_t mask_top = 0;
    int32_t mask_left = 0;
    int32_t mask_bottom = 0;
    int32_t mask_right = 0;
    uint8_t mask_default_color = kPsdMaxAlpha;
    uint32_t section_type = 0;
    const char* unsupported = nullptr;   // o que a camada tem e o DRAW não faz (PsdUnsupportedFeature)
    BorderEffect border;   // o traçado externo dos efeitos de camada
    std::string name;
};

[[nodiscard]] bool PsdTagEquals(const uint8_t tag[4], const char* lit) noexcept;
// nullopt = o DRAW não tem o modo. "pass" (passar através) é o Normal de uma pasta daqui.
[[nodiscard]] std::optional<BlendMode> MapPsdBlendMode(std::string_view key) noexcept;
[[nodiscard]] double ParsePsdResolutionDpi(BigEndianCursor res_cur);
[[nodiscard]] bool ParsePsdLayerRecord(BigEndianCursor& cur, PsdLayerRecord& rec,
                                       PsdVariant variant = PsdVariant::Psd);
// Campo de tamanho que tem 8 bytes no PSB e 4 no PSD.
[[nodiscard]] bool ReadPsdLength(BigEndianCursor& cur, PsdVariant variant, uint64_t& out) noexcept;
// O tamanho de um bloco adicional: no PSB, só alguns (e os de assinatura "8B64") têm 8 bytes.
[[nodiscard]] bool ReadPsdBlockLength(BigEndianCursor& cur, PsdVariant variant, const uint8_t sig[4],
                                      const uint8_t key[4], uint64_t& out) noexcept;

[[nodiscard]] Color32 PsdPixelFromChannels(uint16_t color_mode,
                                           const std::vector<uint8_t>* ch0,
                                           const std::vector<uint8_t>* ch1,
                                           const std::vector<uint8_t>* ch2,
                                           const std::vector<uint8_t>* ch3,
                                           const std::vector<uint8_t>* alpha_ch,
                                           const std::vector<uint8_t>& palette,
                                           size_t idx) noexcept;

// Lado de um retângulo do arquivo, em 64 bits (os cantos podem estourar a conta em 32). Zero = não há
// área; o que não cabe em 32 bits é forjado e também vira zero.
[[nodiscard]] int32_t PsdRectSide(int32_t low, int32_t high) noexcept;

// Os escritores recortam no canvas (pixel fora de [0, canvas_w) x [0, canvas_h) não vira ladrilho)
// e escrevem por trecho de linha dentro de cada ladrilho, sem SetPixel por pixel.
void WritePsdLayerPixels(Layer& layer,
                         const PsdLayerRecord& rec,
                         uint16_t color_mode,
                         const std::unordered_map<int16_t, std::vector<uint8_t>>& decoded,
                         const std::vector<uint8_t>& palette,
                         int32_t canvas_w,
                         int32_t canvas_h);

void WritePsdLayerMask(Layer& layer,
                       const PsdLayerRecord& rec,
                       const std::vector<uint8_t>& mask_data,
                       int32_t canvas_w,
                       int32_t canvas_h);

// Imagem achatada (sem camadas no arquivo) numa camada só.
void WritePsdMergedPixels(Layer& layer,
                          uint16_t color_mode,
                          const std::vector<std::vector<uint8_t>>& merged,
                          const std::vector<uint8_t>& palette,
                          int32_t width,
                          int32_t height);

} // namespace Draw
