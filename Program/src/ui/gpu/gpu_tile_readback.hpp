#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw::Gpu {

struct TileRegion;

// Bytes de um trecho num bloco de transferência (linhas coladas) e a cópia dele para o ladrilho.
[[nodiscard]] size_t RegionBytes(const TileRegion& region) noexcept;
void CopyToTile(const TileRegion& region, const uint8_t* from) noexcept;

// A volta dos pixels da placa para os ladrilhos (LayerSession::Flush), por blocos de transferência
// (PBO): a placa copia para um bloco enquanto o processador esvazia o outro nos ladrilhos. Ler direto
// para a memória comum prende a thread até a placa acabar e, em placa dedicada, é o caminho lento do
// driver. Só os trechos riscados viajam, não o retângulo em volta deles.
class TileReadback {
public:
    TileReadback() = default;
    ~TileReadback() { Reset(); }
    TileReadback(const TileReadback&) = delete;
    TileReadback& operator=(const TileReadback&) = delete;

    // Traz `regions` do alvo de leitura ligado agora e grava nos ladrilhos delas. Só volta com tudo
    // gravado: sem bloco (falta de memória), lê direto para o ladrilho. Devolve os bytes lidos.
    size_t Read(QOpenGLExtraFunctions* gl, const std::vector<const TileRegion*>& regions);
    // Solta os blocos. Pede o contexto corrente.
    void Reset() noexcept;

private:
    static constexpr size_t kSlots = 2;
    static constexpr size_t kSlotBytes = size_t{32} << 20;   // 128 ladrilhos por bloco

    struct Slot {
        GLuint buffer = 0;
        size_t capacity = 0;
        size_t first = 0;   // [first, last) em `regions`: o que a placa está copiando para cá
        size_t last = 0;
    };

    void Issue(Slot& slot, const std::vector<const TileRegion*>& regions, size_t bytes);
    void Drain(Slot& slot, const std::vector<const TileRegion*>& regions);

    QOpenGLExtraFunctions* gl_ = nullptr;
    QOpenGLContext* owner_ = nullptr;
    std::array<Slot, kSlots> slots_{};
    std::vector<size_t> offsets_;   // onde cada trecho começa no bloco dele
};

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
