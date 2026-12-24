#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F43 — formato do seletor de cor. Preferência de interface: não muda a cor nem o documento.
// Os valores vão para o disco: não renumerar.
enum class ColorWheelShape : uint8_t {
    RingSquare = 0,   // anel de matiz + quadrado saturação × valor (o de sempre)
    Square,           // quadrado saturação × valor + barra de matiz
    Triangle,         // anel de matiz + triângulo (matiz, branco, preto)
    Disc              // esfera cromática: matiz no ângulo, saturação no raio + barra de valor
};

inline constexpr uint8_t kColorWheelShapeCount = 4;
inline constexpr ColorWheelShape kDefaultColorWheelShape = ColorWheelShape::RingSquare;

// Apêndice no FIM do settings.bin (depois do de entrada, F48). O leitor antigo ignora bytes
// extras; arquivo sem o apêndice lê o padrão.
inline constexpr char kColorChunkMagic[8] = {'D', 'R', 'A', 'W', 'C', 'L', 'R', '1'};
inline constexpr uint32_t kColorChunkVersion = 1;

struct ColorPickerSettings {
    ColorWheelShape wheel_shape = kDefaultColorWheelShape;
    bool loupe = true;   // F43e: lupa ao arrastar na roda

    bool operator==(const ColorPickerSettings&) const = default;
};

class UserSettingsColorIO {
public:
    // Escreve o apêndice (nada, se for o padrão).
    static void Write(std::ostream& out, const ColorPickerSettings& settings);
    // false = ausente, de outro tipo, corrompido ou com formato desconhecido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, ColorPickerSettings& out);
    // Formato fora da lista volta ao padrão.
    static void Sanitize(ColorPickerSettings& settings) noexcept;
    // Bytes do apêndice que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
