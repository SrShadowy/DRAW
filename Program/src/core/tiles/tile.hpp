#pragma once

#include "../base/types.hpp"
#include <atomic>
#include <memory>
#include <cstring>

namespace Draw {

// Ladrilho padrão idêntico ao Paint Tool SAI 2 (256x256 pixels, 256KB)
class Tile {
public:
    static constexpr int32_t SIZE = 256;
    static constexpr int32_t COORD_SHIFT = 8;
    static constexpr int32_t COORD_MASK = SIZE - 1;
    static constexpr size_t PIXEL_COUNT = SIZE * SIZE;
    static constexpr size_t BYTE_SIZE = PIXEL_COUNT * sizeof(Color32);
    static constexpr size_t ALIGNMENT_BYTES = 64;
    static constexpr size_t MAX_POOLED_BUFFERS = 64;   // até 16 MB reutilizados entre ladrilhos

    static void ReleasePooledBuffers() noexcept;
    // Quantos buffers livres a reserva guarda. Um gesto que refaz grades inteiras a cada passo (o
    // arraste do Mover) sobe o teto enquanto dura, para os ladrilhos soltos num passo servirem ao
    // seguinte em vez de voltarem ao sistema (256 KB cada, com falta de página na volta). Quem
    // sobe devolve a MAX_POOLED_BUFFERS e chama ReleasePooledBuffers ao terminar.
    static constexpr size_t MAX_GESTURE_POOLED_BUFFERS = 2048;   // até 512 MB durante o gesto
    static void SetPooledBufferLimit(size_t limit) noexcept;

    // Criar ou copiar um ladrilho lança std::bad_alloc quando falta memória.
    Tile();
    // Ladrilho com os pixels por escrever (lixo da reserva): só para quem escreve TODOS antes de
    // qualquer leitura. Poupa zerar 256 KB que serão cobertos.
    struct Uninitialized {};
    explicit Tile(Uninitialized);
    ~Tile() noexcept;

    Tile(Tile&& other) noexcept;
    Tile& operator=(Tile&& other) noexcept;

    // Cópia explícita (evita cópias acidentais que degradam desempenho)
    Tile(const Tile& other);
    Tile& operator=(const Tile& other);

    [[nodiscard]] Color32* Data() noexcept { return pixels_; }
    [[nodiscard]] const Color32* Data() const noexcept { return pixels_; }

    [[nodiscard]] Color32 GetPixel(int32_t x, int32_t y) const noexcept {
        return pixels_[y * SIZE + x];
    }

    void SetPixel(int32_t x, int32_t y, Color32 color) noexcept {
        pixels_[y * SIZE + x] = color;
        revision_++;
    }

    void Clear(Color32 color = Color32::Transparent()) noexcept;
    [[nodiscard]] bool IsCompletelyTransparent() const noexcept;

    // Marcação de dirty para re-upload em textura GPU
    [[nodiscard]] bool IsDirty() const noexcept { return is_dirty_; }
    void MarkDirty(bool dirty = true) noexcept { 
        is_dirty_ = dirty; 
        if (dirty) {
            revision_++;
        }
    }

    [[nodiscard]] uint32_t Revision() const noexcept { return revision_; }
    void BumpRevision() noexcept { revision_++; }

private:
    void CopyOpaquePixelHint(const Tile& other) noexcept;

    Color32* pixels_ = nullptr;
    bool is_dirty_ = true;
    uint32_t revision_ = 1;
    // F20: índice de um pixel que tinha alfa na última varredura de IsCompletelyTransparent. É só uma
    // dica, conferida no próprio pixel antes de valer: quem escreve por Data() não precisa avisar e a
    // resposta nunca fica velha. Atômico porque a consulta é const e pode vir de mais de uma thread.
    mutable std::atomic<uint32_t> opaque_pixel_hint_{0};
};

using TilePtr = std::shared_ptr<Tile>;

} // namespace Draw
