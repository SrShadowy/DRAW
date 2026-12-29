#include "canvas_gpu_state.hpp"
#include "canvas_gpu_resources.hpp"
#include "tile_reduction.hpp"
#include "../gpu/gpu_status.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <QCoreApplication>
#include <QTransform>

#if QT_CONFIG(opengl)
#include "../gpu/gpu_context.hpp"
#include "../common/ui_text.hpp"
#include <QMatrix4x4>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

[[nodiscard]] bool IsTileImage(const QImage& image) {
    return image.format() == QImage::Format_ARGB32_Premultiplied && image.width() == Tile::SIZE &&
           image.height() == Tile::SIZE;
}

} // namespace

bool CanvasGpuState::Refuse(const QString& reason) {
    Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, reason);
    return false;
}

void CanvasGpuState::DrawQuad(float x, float y, float width, float height) {
    gl_->glUniform2f(origin_at_, x, y);
    gl_->glUniform2f(extent_at_, width, height);
    context_->DrawUnitQuad();
}

bool CanvasGpuState::Render(const GpuViewDestination& to, const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                      const ViewState& view, QSize logical_size, const QTransform& sheet_to_window) {
    const QSize physical_size = to.physical_size;
    if (to.image && (to.image->format() != QImage::Format_ARGB32_Premultiplied ||
                     to.image->bytesPerLine() != to.image->width() * Gpu::kBytesPerPixel)) {
        return Refuse(UiText::tr("imagem de destino em formato inesperado"));
    }
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(logical_size), canvas.Width(), canvas.Height(),
                                                tx_min, tx_max, ty_min, ty_max);
    if (!EnsureReady()) {
        return Refuse(UiText::tr("OpenGL de mesa indisponível"));
    }
    // Teto único de memória de vídeo: a vista não pode somar ao que o carimbo já segura acima do
    // que a placa tem. A conta usa as posições à vista que ainda não têm textura, o que a vista já
    // segura (inclusive a reserva) e o alvo desta leitura.
    tiles_.BeginFrame();
    const int reduction = TileReductionForScale(view.zoom * physical_size.width() / logical_size.width());
    std::vector<GpuTileTextures::VisibleTile> visible;
    size_t missing_textures = 0;
    for (int32_t ty = ty_min; ty <= ty_max; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            const auto it = tiles.find(MakeTileKey(tx, ty));
            if (it == tiles.end()) {
                continue;
            }
            const uint64_t place = GpuTileTextures::PlaceKey(canvas, tx, ty);
            // O que já tem textura fica marcado como à vista: não sai na limpeza abaixo.
            if (!tiles_.Touch(place, reduction)) {
                ++missing_textures;
            }
            if (IsTileImage(it->second)) {
                visible.push_back({place, &it->second});
            }
        }
    }
    const uint64_t target_bytes =
        static_cast<uint64_t>(physical_size.width()) * physical_size.height() * Gpu::kBytesPerPixel;
    const uint64_t stamp_bytes = Gpu::Settings::TextureBytes(Gpu::Front::Stamp);
    const uint64_t budget = context_->MemoryBudgetBytes();
    const auto needed_bytes = [&] { return tiles_.Bytes(missing_textures, reduction) + target_bytes; };
    if (needed_bytes() + stamp_bytes > budget) {
        tiles_.DropUnused();   // primeiro abre espaço: o que não está à vista sai
    }
    if (needed_bytes() + Gpu::Settings::TextureBytes(Gpu::Front::Stamp) > budget) {
        // Depois pede de volta o que o carimbo guardava para o próximo traço.
        Gpu::Context::ReclaimIdle();
        if (!context_->MakeCurrent()) {
            return Refuse(UiText::tr("OpenGL de mesa indisponível"));
        }
    }
    if (needed_bytes() + Gpu::Settings::TextureBytes(Gpu::Front::Stamp) > budget) {
        // Nem só com o que está à vista cabe: a vista não desenha e devolve tudo que segurava.
        tiles_.DropAll();
        ReportTextureBytes();
        context_->DoneCurrent();
        return Refuse(UiText::tr("a vista não cabe no teto único de memória de vídeo da placa"));
    }
    if (to.surface ? !BindSurface(*to.surface) : !EnsureTarget(physical_size)) {
        context_->DoneCurrent();
        return Refuse(UiText::tr("a placa recusou o alvo de desenho"));
    }

    // A linha 0 do quadro da placa é a de baixo. Para a memória, a projeção põe o topo da janela
    // nela, e a leitura de volta cai direto na ordem de linhas do QImage; na superfície, não.
    const float width_px = static_cast<float>(logical_size.width());
    const float height_px = static_cast<float>(logical_size.height());
    QMatrix4x4 projection;
    if (to.surface) {
        projection.ortho(0, width_px, height_px, 0, -1, 1);
    } else {
        projection.ortho(0, width_px, 0, height_px, -1, 1);
    }
    const int first_row = to.surface ? physical_size.height() - to.region.y() - to.region.height() : to.region.y();
    const QMatrix4x4 transform = projection * QMatrix4x4(sheet_to_window);

    const QColor workspace = CanvasOverlayRenderer::WorkspaceColor();
    gl_->glViewport(0, 0, physical_size.width(), physical_size.height());
    // Só o trecho que vai voltar para a memória é desenhado (na repintura do traço é a vizinhança
    // do carimbo); na vista inteira o recorte é o quadro todo.
    gl_->glEnable(GL_SCISSOR_TEST);
    gl_->glScissor(to.region.x(), first_row, to.region.width(), to.region.height());
    gl_->glClearColor(workspace.redF(), workspace.greenF(), workspace.blueF(), 1);
    gl_->glClear(GL_COLOR_BUFFER_BIT);
    gl_->glEnable(GL_BLEND);
    gl_->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // ladrilhos pré-multiplicados
    gl_->glUseProgram(program_);
    gl_->glUniformMatrix4fv(transform_at_, 1, GL_FALSE, transform.constData());
    gl_->glActiveTexture(GL_TEXTURE0);

    const Color32 paper = canvas.PaperColor();
    gl_->glUniform1i(use_flat_at_, 1);
    gl_->glUniform4f(flat_color_at_, paper.r / Gpu::kChannelMax, paper.g / Gpu::kChannelMax,
                     paper.b / Gpu::kChannelMax, 1);
    DrawQuad(0, 0, static_cast<float>(canvas.Width()), static_cast<float>(canvas.Height()));

    gl_->glUniform1i(use_flat_at_, 0);
    tiles_.UploadReduced(visible, reduction);
    // Ampliação grande mostra os pixels da folha inteiros, como o caminho de sempre.
    const GLint magnify = CanvasOverlayRenderer::NeedsSmoothFilter(view) ? GL_LINEAR : GL_NEAREST;
    bool drew_all = true;
    for (int32_t ty = ty_min; ty <= ty_max && drew_all; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            const auto it = tiles.find(MakeTileKey(tx, ty));
            if (it == tiles.end()) {
                continue;
            }
            const QImage& tile_image = it->second;
            if (!IsTileImage(tile_image)) {
                drew_all = false;
                break;
            }
            // O quadrado para na borda da folha: o ladrilho da ponta sobra para fora dela.
            const int32_t x = tx * Tile::SIZE;
            const int32_t y = ty * Tile::SIZE;
            const int32_t width = std::min<int32_t>(Tile::SIZE, canvas.Width() - x);
            const int32_t height = std::min<int32_t>(Tile::SIZE, canvas.Height() - y);
            const uint64_t place = GpuTileTextures::PlaceKey(canvas, tx, ty);
            gl_->glBindTexture(GL_TEXTURE_2D, tiles_.TextureFor(place, tile_image, reduction));
            gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magnify);
            DrawQuad(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                     static_cast<float>(height));
        }
    }
    if (drew_all && to.surface) {
        gl_->glFlush();   // o Qt compõe a textura com outro contexto
    } else if (drew_all) {
        gl_->glPixelStorei(GL_PACK_ALIGNMENT, Gpu::kBytesPerPixel);
        gl_->glReadPixels(to.region.x(), first_row, to.region.width(), to.region.height(), GL_BGRA, GL_UNSIGNED_BYTE,
                          to.image->bits());
        Gpu::Settings::CountReadback(static_cast<uint64_t>(to.image->sizeInBytes()));
    }
    gl_->glDisable(GL_SCISSOR_TEST);
    tiles_.DropStale();
    ReportTextureBytes();
    context_->DoneCurrent();
    return drew_all || Refuse(UiText::tr("ladrilho composto em formato inesperado"));
}

namespace {

CanvasGpuState* State() {
    static CanvasGpuState* state = nullptr;
    if (!state && QCoreApplication::instance()) {
        // As rotinas de saída rodam da última registrada para a primeira. O contexto registra a dele
        // ao nascer: pedido aqui, antes, ele ainda existe quando a vista devolve as texturas.
        (void)Gpu::Context::Shared();
        state = new CanvasGpuState();
        qAddPostRoutine([]() {
            delete state;
            state = nullptr;
        });
    }
    return state;
}

} // namespace

bool RenderViewWithGpu(QImage& image, QSize physical_size, QPoint read_origin,
                       const CanvasGpuView::TileCache& tiles, const Canvas& canvas, const ViewState& view,
                       QSize logical_size, const QTransform& sheet_to_window) {
    CanvasGpuState* state = State();
    const GpuViewDestination to{&image, nullptr, physical_size, QRect(read_origin, image.size())};
    return state && state->Render(to, tiles, canvas, view, logical_size, sheet_to_window);
}

bool RenderViewOnSurface(const Gpu::SurfaceTarget& surface, const QRect& physical,
                         const CanvasGpuView::TileCache& tiles, const Canvas& canvas, const ViewState& view,
                         QSize logical_size, const QTransform& sheet_to_window) {
    CanvasGpuState* state = State();
    const GpuViewDestination to{nullptr, &surface, surface.size, physical};
    return state && state->Render(to, tiles, canvas, view, logical_size, sheet_to_window);
}

} // namespace Draw

#else // sem OpenGL neste Qt: a vista fica sempre no caminho de sempre

namespace Draw {

bool RenderViewWithGpu(QImage&, QSize, QPoint, const CanvasGpuView::TileCache&, const Canvas&,
                       const ViewState&, QSize, const QTransform&) {
    return false;
}

bool RenderViewOnSurface(const Gpu::SurfaceTarget&, const QRect&, const CanvasGpuView::TileCache&, const Canvas&,
                         const ViewState&, QSize, const QTransform&) {
    return false;
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
