#include <chrono>
#include <cstdio>
static double TmpNow(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
#include "gpu_layer_session.hpp"

#if QT_CONFIG(opengl)
#include "gpu_stroke_view.hpp"
#include "../../core/canvas/canvas.hpp"

#include <QPainter>
#include <algorithm>
#include <cstring>

namespace Draw::Gpu {

void Box::Include(const Box& other) noexcept {
    if (other.Empty()) {
        return;
    }
    if (Empty()) {
        *this = other;
        return;
    }
    x0 = std::min(x0, other.x0);
    y0 = std::min(y0, other.y0);
    x1 = std::max(x1, other.x1);
    y1 = std::max(y1, other.y1);
}

LayerSession::LayerSession() : stroke_view_(std::make_unique<GpuStrokeView>()) {}
LayerSession::~LayerSession() = default;

bool LayerSession::MakeCurrent() { return context_ != nullptr && context_->MakeCurrent(); }

QString LayerSession::Validate(const Canvas& canvas, int64_t tool_bytes, int64_t tool_side) const {
    Context* context = Context::Shared();
    if (!context) {
        return QStringLiteral("sem aplicativo gráfico");
    }
    if (!context->OnOwnThread()) {
        return QStringLiteral("operação fora da thread da interface");
    }
    if (!context->MakeCurrent()) {
        return QStringLiteral("OpenGL de mesa indisponível");
    }
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    const int max_side = context->MaxTextureSide();
    QString error;
    if (width <= 0 || height <= 0) {
        error = QStringLiteral("folha sem área");
    } else if (width > max_side || height > max_side || tool_side > max_side) {
        error = QStringLiteral("folha ou ferramenta acima do limite de textura da placa (%1 px)").arg(max_side);
    } else {
        const uint64_t view_bytes = Settings::TextureBytes(Front::View);
        const uint64_t bytes = static_cast<uint64_t>(width) * height * kBytesPerPixel +
                               static_cast<uint64_t>(tool_bytes) + view_bytes + stroke_view_->TextureBytes();
        const uint64_t budget = context->MemoryBudgetBytes();
        if (bytes > budget) {
            error = QStringLiteral("a operação pede %1 MB de memória de vídeo (a vista já segura %2 MB), "
                                   "acima do teto único de %3 MB da placa")
                        .arg(bytes / kBytesPerMegabyte)
                        .arg(view_bytes / kBytesPerMegabyte)
                        .arg(budget / kBytesPerMegabyte);
        }
    }
    context->DoneCurrent();
    return error;
}

QString LayerSession::Begin(const Canvas& canvas, SparseGrid& grid, int64_t tool_bytes, int64_t tool_side) {
    const QString error = Validate(canvas, tool_bytes, tool_side);
    if (!error.isEmpty()) {
        return error;
    }
    context_ = Context::Shared();
    if (!context_->MakeCurrent()) {
        return QStringLiteral("OpenGL de mesa indisponível");
    }
    gl_ = context_->Gl();
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    grid_ = &grid;
    sheet_w_ = width;
    sheet_h_ = height;
    if (!EnsureLayer()) {
        grid_ = nullptr;   // recusada: não há operação aberta (InSession)
        return QStringLiteral("a placa recusou a textura da camada");
    }
    uploaded_.clear();
    ahead_.clear();
    pending_ = Box{};
    resident_ = false;
    return QString();
}

bool LayerSession::EnsureLayer() {
    if (layer_target_ && layer_w_ == sheet_w_ && layer_h_ == sheet_h_) {
        return true;
    }
    layer_target_.Reset();
    layer_.Reset();
    layer_.Reset(gl_, context_->MakeTexture(GL_RGBA8, sheet_w_, sheet_h_, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false));
    layer_target_.Reset(gl_, context_->MakeTarget(layer_.Id(), 0));
    if (!layer_target_) {
        // Textura sem alvo não serve para nada: guardada, a próxima operação a tomaria por pronta.
        layer_.Reset();
        layer_w_ = layer_h_ = 0;
        return false;
    }
    layer_w_ = sheet_w_;
    layer_h_ = sheet_h_;
    return true;
}

void LayerSession::UploadTiles(const Box& box) {
    static const std::vector<uint8_t> kEmptyTile(Tile::BYTE_SIZE, 0);
    const SparseGrid& source = *grid_;
    gl_->glBindTexture(GL_TEXTURE_2D, layer_.Id());
    gl_->glPixelStorei(GL_UNPACK_ROW_LENGTH, Tile::SIZE);
    uint64_t sent = 0;
    for (int32_t ty = box.y0 / Tile::SIZE; ty * Tile::SIZE < box.y1; ++ty) {
        for (int32_t tx = box.x0 / Tile::SIZE; tx * Tile::SIZE < box.x1; ++tx) {
            if (!uploaded_.insert(TileKey(tx, ty)).second) {
                continue;
            }
            const Tile* tile = source.GetTile(tx, ty);
            const void* pixels = tile ? static_cast<const void*>(tile->Data()) : kEmptyTile.data();
            const int32_t width = std::min<int32_t>(Tile::SIZE, sheet_w_ - tx * Tile::SIZE);
            const int32_t height = std::min<int32_t>(Tile::SIZE, sheet_h_ - ty * Tile::SIZE);
            gl_->glTexSubImage2D(GL_TEXTURE_2D, 0, tx * Tile::SIZE, ty * Tile::SIZE, width, height, GL_RGBA,
                                 GL_UNSIGNED_BYTE, pixels);
            ++sent;
        }
    }
    gl_->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    Settings::CountUploadedTiles(Front::Stamp, sent);
}

void LayerSession::BindLayerTarget() {
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_.Id());
    gl_->glViewport(0, 0, sheet_w_, sheet_h_);
}

bool LayerSession::ReserveCopies(int64_t side) {
    const int64_t sheet_side = std::max(sheet_w_, sheet_h_);
    return MakeCurrent() && EnsureBoxCopy(static_cast<int32_t>(std::min(side, sheet_side))) && EnsurePixelCopy();
}

bool LayerSession::EnsureBoxCopy(int32_t side) {
    if (box_target_ && box_side_ >= side) {
        return true;
    }
    box_target_.Reset();
    box_copy_.Reset();
    box_copy_.Reset(gl_, context_->MakeTexture(GL_RGBA8, side, side, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false));
    box_target_.Reset(gl_, context_->MakeTarget(box_copy_.Id(), 0));
    if (!box_target_) {
        box_copy_.Reset();
        box_side_ = 0;
        return false;
    }
    box_side_ = side;
    return true;
}

bool LayerSession::EnsurePixelCopy() {
    if (pixel_target_) {
        return true;
    }
    pixel_copy_.Reset(gl_, context_->MakeTexture(GL_RGBA8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false));
    pixel_target_.Reset(gl_, context_->MakeTarget(pixel_copy_.Id(), 0));
    return static_cast<bool>(pixel_target_);
}

GLuint LayerSession::CopyBox(const Box& box) {
    if (!EnsureBoxCopy(std::max(box.Width(), box.Height()))) {
        return 0;
    }
    gl_->glBindFramebuffer(GL_READ_FRAMEBUFFER, layer_target_.Id());
    gl_->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, box_target_.Id());
    gl_->glBlitFramebuffer(box.x0, box.y0, box.x1, box.y1, 0, 0, box.Width(), box.Height(), GL_COLOR_BUFFER_BIT,
                           GL_NEAREST);
    return box_copy_.Id();
}

Color32 LayerSession::ReadPixel(int32_t x, int32_t y) {
    if (x < 0 || y < 0 || x >= sheet_w_ || y >= sheet_h_ || !MakeCurrent()) {
        return Color32::Transparent();
    }
    UploadTiles(Box{x, y, x + 1, y + 1});
    if (!EnsurePixelCopy()) {
        return Color32::Transparent();
    }
    // O pixel é copiado para uma textura de 1×1 e lido dela, não da camada: ler direto da textura
    // grande a cada carimbo fazia o driver tratá-la como "lida pelo processador" e todos os traços
    // seguintes ficavam ~5 ms mais lentos por evento (medido: docs/GPU.md, "Modos de pintura").
    Color32 pixel;
    gl_->glBindFramebuffer(GL_READ_FRAMEBUFFER, layer_target_.Id());
    gl_->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, pixel_target_.Id());
    gl_->glBlitFramebuffer(x, y, x + 1, y + 1, 0, 0, 1, 1, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, pixel_target_.Id());
    gl_->glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
    Settings::CountReadback(sizeof(pixel));
    return pixel;
}

void LayerSession::MarkAhead(const TileRegion& region) {
    pending_.Include(Box{region.x0, region.y0, region.x1 + 1, region.y1 + 1});
    // Vários passos tocam o mesmo ladrilho em trechos diferentes antes de uma volta: vale a união.
    const auto [slot, is_new] = ahead_.try_emplace(TileKey(region.tx, region.ty), region);
    if (!is_new) {
        slot->second.x0 = std::min(slot->second.x0, region.x0);
        slot->second.y0 = std::min(slot->second.y0, region.y0);
        slot->second.x1 = std::max(slot->second.x1, region.x1);
        slot->second.y1 = std::max(slot->second.y1, region.y1);
        slot->second.tile = region.tile;
    }
}

void LayerSession::Flush() {
    if (pending_.Empty() || !MakeCurrent()) {
        return;
    }
    const Box box = pending_;
    const double a0=TmpNow(); gl_->glFinish(); const double a1=TmpNow();
    readback_.resize(static_cast<size_t>(box.Width()) * box.Height() * kBytesPerPixel);
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_.Id());
    gl_->glReadPixels(box.x0, box.y0, box.Width(), box.Height(), GL_RGBA, GL_UNSIGNED_BYTE, readback_.data());
    Settings::CountReadback(readback_.size());
    const double a2=TmpNow();
    const size_t row_bytes = static_cast<size_t>(box.Width()) * kBytesPerPixel;
    // Cada ladrilho recebe o seu trecho da caixa lida; um não depende do outro, então a cópia vai em
    // paralelo. Medido em 2026-12-21 (folha 9999², Óleo Real 5000 px, ~400 ladrilhos por volta): a
    // cópia em série custava ~10 ms por volta. A ordem não muda o resultado.
    copy_list_.clear();
    for (const auto& [key, region] : ahead_) {
        copy_list_.push_back(&region);
    }
    const int tile_count = static_cast<int>(copy_list_.size());
    const uint8_t* const pixels = readback_.data();
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) if(tile_count >= kParallelCopyMinTiles)
#endif
    for (int i = 0; i < tile_count; ++i) {
        const TileRegion& region = *copy_list_[static_cast<size_t>(i)];
        Color32* tile = region.tile->Data();
        const int32_t tile_left = region.tx * Tile::SIZE;
        const int32_t tile_top = region.ty * Tile::SIZE;
        for (int32_t y = region.y0; y <= region.y1; ++y) {
            const uint8_t* from = pixels + static_cast<size_t>(y - box.y0) * row_bytes +
                                  static_cast<size_t>(region.x0 - box.x0) * kBytesPerPixel;
            Color32* to = tile + static_cast<size_t>(y - tile_top) * Tile::SIZE + (region.x0 - tile_left);
            std::memcpy(to, from, static_cast<size_t>(region.x1 - region.x0 + 1) * kBytesPerPixel);
        }
        region.tile->MarkDirty();
    }
    ahead_.clear();
    pending_ = Box{};
    std::fprintf(stderr,"TMP flush finish %.1f read %.1f copy %.1f MB %.1f\n",a1-a0,a2-a1,TmpNow()-a2,readback_.size()/1e6);
}

bool LayerSession::BeginResident(const Canvas& canvas, const Layer& layer) {
    resident_ = stroke_view_->Begin(canvas, layer, TextureBytes() + Settings::TextureBytes(Front::View));
    return resident_;
}

void LayerSession::PaintResidentOver(QPainter& painter, const Canvas& canvas, const ViewState& view,
                                     QSize logical_size, const QRect& screen_rect) {
    if (!resident_) {
        return;
    }
    const GpuStrokeView::ResidentLayer layer{layer_.Id(), sheet_w_, sheet_h_, &ahead_};
    stroke_view_->PaintOver(painter, canvas, view, logical_size, screen_rect, layer);
}

void LayerSession::PaintResidentOnSurface(const SurfaceTarget& surface, const Canvas& canvas, const ViewState& view,
                                          QSize logical_size, double device_pixel_ratio, const QRect& screen_rect) {
    if (!resident_) {
        return;
    }
    const GpuStrokeView::ResidentLayer layer{layer_.Id(), sheet_w_, sheet_h_, &ahead_};
    stroke_view_->PaintOnSurface(surface, canvas, view, logical_size, device_pixel_ratio, screen_rect, layer);
}

void LayerSession::End() {
    Flush();
    if (resident_) {
        const double e0=TmpNow();
        stroke_view_->End();
        std::fprintf(stderr,"TMP soltar texturas do traco %.1f\n",TmpNow()-e0);
        resident_ = false;
    }
    uploaded_.clear();
    grid_ = nullptr;
}

void LayerSession::ReleaseIdle() {
    if (InSession() || gl_ == nullptr) {
        return;
    }
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    layer_target_.Reset();
    box_target_.Reset();
    pixel_target_.Reset();
    layer_.Reset();
    box_copy_.Reset();
    pixel_copy_.Reset();
    layer_w_ = layer_h_ = 0;
    box_side_ = 0;
}

uint64_t LayerSession::TextureBytes() const noexcept {
    const uint64_t layer_bytes = static_cast<uint64_t>(layer_w_) * layer_h_ * kBytesPerPixel;
    const uint64_t box_bytes = static_cast<uint64_t>(box_side_) * box_side_ * kBytesPerPixel;
    return layer_bytes + box_bytes + stroke_view_->TextureBytes();
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
