#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>

namespace Draw {

// F23b — opções do balde. Guardadas num apêndice no FIM do settings.bin, depois do de atalhos (F12):
// o leitor v1 e o de atalhos ignoram bytes extras, então um build anterior abre o arquivo novo sem
// perder nada. Opções no padrão = nenhum apêndice (o arquivo fica byte a byte igual ao de antes).
inline constexpr char kBucketChunkMagic[8] = {'D', 'R', 'A', 'W', 'B', 'K', 'T', '1'};
inline constexpr uint32_t kBucketChunkVersion = 1;
// F23f: a varinha usa o mesmo bloco, com magic próprio, logo depois do do balde.
inline constexpr char kWandChunkMagic[8] = {'D', 'R', 'A', 'W', 'W', 'N', 'D', '1'};
using ChunkMagic = char[8];

// Tolerância: diferença média por canal (RGBA, 0–255) entre o pixel e o ponto clicado.
inline constexpr int32_t kDefaultBucketTolerance = 15;
inline constexpr int32_t kMaxBucketTolerance = 255;
// Expandir (> 0) ou contrair (< 0) a região, em pixels. Expandir passa por baixo da linha.
inline constexpr int32_t kMaxBucketExpandPx = 16;
// F23d: fechar vãos — aberturas na linha de até isto (px) não deixam o balde vazar. 0 = desligado.
inline constexpr int32_t kMaxBucketGapPx = 32;

// F23c — de onde o balde lê para detectar a região (sempre escreve só na camada ativa). Valor gravado.
enum class BucketSource : uint8_t {
    CurrentLayer = 0,     // a camada ativa (o de sempre)
    AllVisible = 1,       // o que se vê: todas as camadas visíveis compostas
    ReferenceLayers = 2,  // só as camadas marcadas como referência (nenhuma marcada = camada ativa)
};
inline constexpr uint8_t kMaxBucketSource = static_cast<uint8_t>(BucketSource::ReferenceLayers);

// F23e — gesto do balde. Clique = o de sempre (um preenchimento por clique); Arrastar = cada área
// tocada no arraste é preenchida; Laço = preenche as áreas fechadas dentro do laço; Forma (F63) = o laço
// desenhado já sai preenchido, com borda suave. Valor gravado (um build sem a F63 lê 3 como Clique).
enum class BucketGesture : uint8_t {
    Click = 0,
    Drag = 1,
    Lasso = 2,
    Shape = 3,
};
inline constexpr uint8_t kMaxBucketGesture = static_cast<uint8_t>(BucketGesture::Shape);

// Ligado: o "Fechar vãos" sugerido ao marcar "Fechar formas abertas" com o slider em 0.
inline constexpr int32_t kDefaultLassoGapPx = 8;

// Laço e Forma juntam o caminho do gesto e só pintam ao soltar.
[[nodiscard]] inline constexpr bool CollectsLasso(BucketGesture gesture) noexcept {
    return gesture == BucketGesture::Lasso || gesture == BucketGesture::Shape;
}

struct BucketSettings {
    int32_t tolerance = kDefaultBucketTolerance;
    int32_t expand_px = 0;
    bool antialias = false;   // borda suave de 1 px em volta da região
    BucketSource source = BucketSource::CurrentLayer;
    int32_t gap_close_px = 0;   // F23d
    BucketGesture gesture = BucketGesture::Click;   // F23e (só o balde; a varinha ignora)
    // Laço: "Fechar formas abertas" — usa gap_close_px para tratar forma quase fechada como fechada.
    bool lasso_close_gaps = false;

    bool operator==(const BucketSettings&) const = default;
};

// F23f: a varinha nasce detectando em todas as camadas visíveis — o caso comum é a linha numa
// camada e a cor em outra. "Camada atual" continua disponível no painel da varinha.
inline constexpr BucketSource kDefaultWandSource = BucketSource::AllVisible;

inline BucketSettings DefaultWandSettings() noexcept {
    BucketSettings settings;
    settings.source = kDefaultWandSource;
    return settings;
}

class UserSettingsBucketIO {
public:
    // Escreve o apêndice (nada, se `settings` for igual a `baseline`). `settings` já vem sanitizado.
    // O baseline permite que a varinha tenha um padrão próprio (todas as visíveis) sem gravar bloco.
    static void Write(std::ostream& out, const BucketSettings& settings,
                      const ChunkMagic& magic = kBucketChunkMagic,
                      const BucketSettings& baseline = BucketSettings{});
    // Lê o apêndice que começa em `data`. Ausente, de outra versão ou corrompido devolve false
    // sem tocar em `out`.
    static bool Read(const uint8_t* data, size_t size, BucketSettings& out,
                     const ChunkMagic& magic = kBucketChunkMagic);
    // Bytes do apêndice com `magic` que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size, const ChunkMagic& magic) noexcept;
    // Traz cada campo para a sua faixa. Idempotente.
    static void Sanitize(BucketSettings& settings) noexcept;
};

} // namespace Draw
