#pragma once

#include "big_endian_writer.hpp"
#include "psd_format.hpp"
#include "../core/layers/layer.hpp"
#include "../core/base/types.hpp"
#include <cstddef>
#include <vector>

namespace Draw {

inline constexpr size_t kPsdPixelChannels = 4;        // alfa (-1), vermelho, verde, azul
inline constexpr std::streamoff kPsdLengthFieldBytes = 4;

enum class PsdEntryKind {
    Pixels,      // camada com pixels
    FolderEnd,   // marcador de fim de pasta ("</Layer group>"), vem antes das filhas
    Folder,      // o registro da pasta, depois das filhas
};

// Um registro de camada a gravar. `length_at` guarda onde ficou o tamanho de cada canal no
// registro: ele só é conhecido depois de comprimir os pixels.
struct PsdLayerEntry {
    const Layer* layer = nullptr;
    PsdEntryKind kind = PsdEntryKind::Pixels;
    RectI rect;        // pixels, já dentro do canvas (vazio = sem pixels)
    RectI mask_rect;   // máscara, já dentro do canvas
    std::vector<std::streamoff> length_at;

    [[nodiscard]] bool HasMask() const noexcept { return kind != PsdEntryKind::FolderEnd && layer->HasMask(); }
};

// Chave de 4 letras do modo no PSD. O Limiar 1-bit não tem par e sai como Normal.
[[nodiscard]] const char* PsdBlendKey(BlendMode mode) noexcept;

// Modos em que a opacidade do DRAW age antes do corte (Adição, Sombra, Subexposição, Luz linear):
// no PSD isso é a opacidade de preenchimento ("iOpa"), como o SAI grava; a do registro fica 100%.
[[nodiscard]] bool PsdUsesFillOpacity(BlendMode mode) noexcept;

// O registro inteiro (retângulo, canais com tamanho provisório, modo, opacidade, flags, máscara,
// nome e blocos adicionais).
void WritePsdLayerRecord(BigEndianWriter& out, PsdLayerEntry& entry, PsdVariant variant);

// Campo de tamanho da variante (4 ou 8 bytes). Patch: regrava o que está em `at`; false = não cabe.
void WritePsdLength(BigEndianWriter& out, PsdVariant variant, uint64_t value);
[[nodiscard]] bool PatchPsdLength(BigEndianWriter& out, PsdVariant variant, std::streamoff at, uint64_t value);

} // namespace Draw
