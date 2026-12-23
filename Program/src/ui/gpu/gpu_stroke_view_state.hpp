#pragma once

// Estado do GpuStrokeView, dividido entre gpu_stroke_view.cpp (o que o traço prepara e segura) e
// gpu_stroke_view_paint.cpp (o quadro). Só esses dois arquivos o incluem.
#include "gpu_stroke_view.hpp"

#if QT_CONFIG(opengl)

#include "gpu_composed_tile.hpp"
#include "gpu_context.hpp"
#include "gpu_handles.hpp"
#include "gpu_stack_tiles.hpp"
#include "gpu_surface_target.hpp"
#include <QMatrix4x4>
#include <unordered_map>
#include <vector>

namespace Draw {

// Devolve o contexto à plataforma ao sair do escopo, inclusive nos retornos de falha.
struct ContextRelease {
    Gpu::Context* context = nullptr;
    ~ContextRelease() {
        if (context) {
            context->DoneCurrent();
        }
    }
};

// Camadas de baixo e de cima de um ladrilho, como textura (0 = nada toca o ladrilho nessa parte).
struct TileParts {
    Gpu::Texture below;
    Gpu::Texture above;
    bool smooth = false;   // filtro com que as texturas estão configuradas agora
};

// Onde cada programa recebe o lugar do ladrilho.
struct TilePlace {
    GLuint program = 0;
    GLint transform = -1;
    GLint origin = -1;
    GLint extent = -1;
};

// Um quadro da região riscada: o alvo e o jeito de desenhar nele.
struct StrokeFrame {
    GLuint framebuffer = 0;
    QSize physical_size;        // a janela inteira
    QRect physical;             // o trecho, com a linha 0 em cima
    QRect wanted;               // o mesmo trecho em pixels lógicos
    QSize logical_size;
    double device_pixel_ratio = 1;
    bool first_row_is_top = true;   // para a memória; na superfície da janela a linha 0 é a de baixo
    bool reduced_levels = false;    // o resto da tela é a imagem reduzida por níveis (vista pela placa)
    bool outline_below = true;      // o contorno da folha entra por baixo das camadas (vista pelo processador)
};

struct GpuStrokeView::State {
    Gpu::Context* context = nullptr;
    QOpenGLExtraFunctions* gl = nullptr;
    GLuint program = 0;
    Gpu::Uniforms uniforms;
    GLint has_below_at = -1;
    GLint has_above_at = -1;
    bool program_tried = false;
    GpuComposedTile composed;
    GpuStackTiles stack;   // a pilha que não é só Normal
    Gpu::Texture target_texture;
    Gpu::Framebuffer target;
    QSize target_size;
    Gpu::Framebuffer surface_target;        // F64b: a superfície da janela presa a um quadro deste contexto
    uint64_t surface_generation = 0;
    LayerSandwich sandwich;
    LayerFilter below_filter;
    LayerFilter above_filter;
    std::unordered_map<uint64_t, TileParts> parts;
    std::vector<TileRef> scratch_refs;
    std::vector<Color32> scratch_pixels;

    [[nodiscard]] bool EnsureProgram();
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    [[nodiscard]] bool BindSurface(const Gpu::SurfaceTarget& surface);
    void DrawTiles(const StrokeFrame& frame, const Canvas& canvas, const ViewState& view,
                   const ResidentLayer& resident);
    void DrawComposedTile(const TilePlace& place, const StrokeFrame& frame, const QMatrix4x4& to_window,
                          const QRectF& on_sheet, bool reduced_levels);
    [[nodiscard]] GLuint Upload(bool has_content, bool smooth);
    [[nodiscard]] TileParts& PartsOf(const Canvas& canvas, int32_t tx, int32_t ty, bool smooth);
    void PrepareSimple(bool smooth);
    void BindSimple(const Canvas& canvas, int32_t tx, int32_t ty, bool smooth);
    void DropParts();
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
