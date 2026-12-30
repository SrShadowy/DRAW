#pragma once

#include "gpu_context.hpp"
#include "gpu_handles.hpp"
#include "gpu_layer_session.hpp"

#include <cstdint>
#include <unordered_set>
#include <vector>

#if QT_CONFIG(opengl)

namespace Draw {

class Selection;

namespace Gpu {

// Como o programa da placa deve ler a seleção (o valor vai direto para o uniforme).
enum class SelectionShape : int {
    None = 0,   // sem seleção: tudo vale
    Rect = 1,   // só a caixa
    Mask = 2,   // a caixa e a máscara
};

// A seleção do documento como textura de um canal do tamanho da folha, para o programa de qualquer
// ferramenta respeitar a seleção sem voltar ao processador. Enviada ladrilho a ladrilho, como a
// camada, e guardada entre operações enquanto a seleção for a mesma (Selection::Revision).
class SelectionMask {
public:
    // Passa a valer para `selection` numa folha `width`×`height`. false = a placa recusou a textura.
    [[nodiscard]] bool Prepare(Context& context, const Selection& selection, int32_t width, int32_t height);
    // Envia os ladrilhos da máscara em `box` que ainda não foram (ladrilho que não existe = fora da
    // seleção). Sem máscara (seleção retangular ou nenhuma) não faz nada.
    void UploadTiles(const Box& box);

    // Solta a textura da máscara (a próxima Prepare a cria e envia de novo).
    void Drop();

    [[nodiscard]] SelectionShape Shape() const noexcept { return shape_; }
    // Caixa da seleção em pixels da folha, x1/y1 exclusivos.
    [[nodiscard]] const Box& Bounds() const noexcept { return bounds_; }
    [[nodiscard]] GLuint Texture() const noexcept { return shape_ == SelectionShape::Mask ? texture_.Id() : 0; }
    [[nodiscard]] uint64_t TextureBytes() const noexcept;
    // Memória de vídeo que `selection` vai pedir numa folha deste tamanho.
    [[nodiscard]] static int64_t MaskBytes(int32_t width, int32_t height) noexcept { return int64_t{width} * height; }
    [[nodiscard]] static int64_t BytesFor(const Selection& selection, int32_t width, int32_t height) noexcept;

private:
    Context* context_ = nullptr;
    const Selection* selection_ = nullptr;
    SelectionShape shape_ = SelectionShape::None;
    Box bounds_;
    ::Draw::Gpu::Texture texture_;
    int32_t width_ = 0;
    int32_t height_ = 0;
    uint64_t revision_ = 0;
    std::unordered_set<uint64_t> uploaded_;
    std::vector<uint8_t> tile_alpha_;   // o alfa de um ladrilho, na ordem do envio
};

} // namespace Gpu
} // namespace Draw

#endif // QT_CONFIG(opengl)
