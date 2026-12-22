#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)

#include "../gpu/gpu_handles.hpp"
#include <QImage>
#include <QOpenGLExtraFunctions>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Draw {

class Canvas;

// As texturas dos ladrilhos compostos que a vista pela placa desenha (F64a): UMA por posição de
// ladrilho. Quando o ladrilho é repintado (a chave do QImage muda), a mesma textura recebe a
// imagem nova, então a vista nunca segura mais texturas que posições que esteve mostrando.
//
// Era uma textura por chave de QImage. Num traço pesado pelo processador cada quadro repinta
// centenas de ladrilhos, cada um com chave nova, e as texturas antigas só saíam 120 quadros
// depois: no uso real a vista chegou a 12 GB e travou a si mesma e ao carimbo no teto de memória.
class GpuTileTextures {
public:
    void Attach(QOpenGLExtraFunctions* gl) noexcept { gl_ = gl; }
    // A posição de um ladrilho de um documento. Dois documentos abertos podem cair na mesma chave:
    // a textura então troca de imagem a cada vez (a chave da imagem é conferida), sem desenhar errado.
    [[nodiscard]] static uint64_t PlaceKey(const Canvas& canvas, int32_t tx, int32_t ty) noexcept;

    // Começa um quadro: "usada neste quadro" passa a valer do zero.
    void BeginFrame() noexcept { ++frame_; }
    // A posição já tem textura? Se tem, fica marcada como usada neste quadro.
    [[nodiscard]] bool Touch(uint64_t place);
    // Textura da posição, com `tile_image` dentro: enviada só quando a imagem mudou.
    [[nodiscard]] GLuint TextureFor(uint64_t place, const QImage& tile_image);

    // Solta as que não foram usadas neste quadro e a reserva: fica só o que está à vista.
    void DropUnused();
    // Solta tudo (a vista não vai desenhar: o carimbo pode precisar do espaço).
    void DropAll();
    // Fim de quadro normal: as que estão há muitos quadros sem uso vão para a reserva ou saem.
    void DropStale();

    // Memória de vídeo, com os níveis reduzidos, das texturas que existem mais `missing` que ainda
    // seriam criadas (a reserva cobre parte delas).
    [[nodiscard]] uint64_t Bytes(size_t missing = 0) const noexcept;

private:
    struct TileTexture {
        Gpu::Texture id;
        qint64 image_key = 0;      // QImage::cacheKey() do que está na textura
        uint64_t last_frame = 0;
    };

    QOpenGLExtraFunctions* gl_ = nullptr;
    std::unordered_map<uint64_t, TileTexture> textures_;   // chave: PlaceKey
    std::vector<Gpu::Texture> spare_;
    uint64_t frame_ = 0;
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
