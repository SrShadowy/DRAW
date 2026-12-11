#pragma once

#include "../brush/brush_preset.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F21c/F21i — arquivo de UM pincel: cabeçalho mágico + versão, chunks "tag + tamanho" e META em
// JSON (o mesmo dos presets). As máscaras (ponta, quadros e textura) vão cruas em 8 bits, zlib. O
// preset gravado é sempre customizado (is_builtin = false) e sem caminhos locais.
inline constexpr char kBrushFileMagic[16] = "DRAW_BRUSH_V01";
inline constexpr uint32_t kBrushFileVersion = 1;
inline constexpr int kBrushFileMaxMaskSide = 512;   // mesmo teto das pontas e texturas
inline constexpr std::size_t kBrushFileMaxFrames = 32;   // mesmo teto da importação (.gih)

// O arquivo inteiro em memória (o armazenamento compara com o que está no disco antes de regravar).
[[nodiscard]] bool BrushFileBytes(const BrushPreset& preset, std::vector<uint8_t>& out_bytes);
// Gravação atômica (temporário + .bak + renomear) de bytes já montados.
[[nodiscard]] bool WriteBrushFileBytes(const std::string& file_path, const std::vector<uint8_t>& bytes);

[[nodiscard]] bool SaveBrushFile(const std::string& file_path, const BrushPreset& preset);

// Carrega um pincel em `out_preset`, com as máscaras em params.custom_tip/tip_frames/texture e os
// caminhos locais vazios (quem chama grava os PNGs). false = cabeçalho, chunk ou META inválido.
[[nodiscard]] bool LoadBrushFile(const std::string& file_path, BrushPreset& out_preset);

} // namespace Draw
