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

inline constexpr int kBrushFileZlibLevel = 6;
inline constexpr std::size_t kBrushFileMaxBytes = 64u << 20;   // teto de leitura (entrada não confiável)

// O arquivo inteiro em memória (o armazenamento compara com o que está no disco antes de regravar).
// `mask_zlib_level` 0 grava as máscaras sem compressão (o pacote .drawbrushes comprime tudo junto).
[[nodiscard]] bool BrushFileBytes(const BrushPreset& preset, std::vector<uint8_t>& out_bytes,
                                  int mask_zlib_level = kBrushFileZlibLevel);
// Gravação atômica (temporário + .bak + renomear) de bytes já montados.
[[nodiscard]] bool WriteBrushFileBytes(const std::string& file_path, const std::vector<uint8_t>& bytes);

[[nodiscard]] bool SaveBrushFile(const std::string& file_path, const BrushPreset& preset);

// Quando as máscaras são abertas. `WhenUsed` (a biblioteca, na abertura do programa) confere só a
// estrutura do arquivo e guarda a máscara comprimida; se ela não abrir na hora do uso, vem de
// `backup_path` (o .bak, lido só então) ou fica vazia (BrushTip::FailedToOpen).
struct BrushMaskLoading {
    enum class When { Now, WhenUsed } when = When::Now;
    std::string backup_path = {};
};

// Carrega um pincel em `out_preset`, com as máscaras em params.custom_tip/tip_frames/texture e os
// caminhos locais vazios (quem chama grava os PNGs). false = cabeçalho, chunk ou META inválido.
[[nodiscard]] bool LoadBrushFile(const std::string& file_path, BrushPreset& out_preset,
                                 const BrushMaskLoading& masks = {});
// O mesmo, a partir dos bytes já em memória (entrada do pacote .drawbrushes).
[[nodiscard]] bool ParseBrushFileBytes(const uint8_t* data, std::size_t size, BrushPreset& out_preset,
                                       const BrushMaskLoading& masks = {});

} // namespace Draw
