#include "gpu_layer_session.hpp"

#if QT_CONFIG(opengl)
#include "gpu_stroke_view.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../common/ui_text.hpp"

#include <QPainter>
#include <algorithm>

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

bool LayerSession::Attach() {
    Context* context = Context::Shared();
    if (!context || !context->OnOwnThread() || !context->MakeCurrent()) {
        return false;
    }
    context_ = context;
    gl_ = context->Gl();
    return true;
}

void LayerSession::WarmUpResident() { stroke_view_->WarmUp(*context_); }

bool LayerSession::MakeCurrent() { return context_ != nullptr && context_->MakeCurrent(); }

QString LayerSession::Validate(const Canvas& canvas, int64_t tool_bytes, int64_t tool_side) const {
    Context* context = Context::Shared();
    if (!context) {
        return UiText::tr("sem aplicativo gráfico");
    }
    if (!context->OnOwnThread()) {
        return UiText::tr("operação fora da thread da interface");
    }
    if (!context->MakeCurrent()) {
        return UiText::tr("OpenGL de mesa indisponível");
    }
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    const int max_side = context->MaxTextureSide();
    QString error;
    if (width <= 0 || height <= 0) {
        error = UiText::tr("folha sem área");
    } else if (width > max_side || height > max_side || tool_side > max_side) {
        error = UiText::tr("folha ou ferramenta acima do limite de textura da placa (%1 px)").arg(max_side);
    } else {
        const uint64_t view_bytes = Settings::TextureBytes(Front::View);
        const uint64_t bytes = static_cast<uint64_t>(width) * height * kBytesPerPixel +
                               static_cast<uint64_t>(tool_bytes) + view_bytes + stroke_view_->TextureBytes();
        const uint64_t budget = context->MemoryBudgetBytes();
        if (bytes > budget) {
            error = UiText::tr("a operação pede %1 MB de memória de vídeo (a vista já segura %2 MB), "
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
    if (!Attach()) {
        return UiText::tr("OpenGL de mesa indisponível");
    }
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    grid_ = &grid;
    sheet_w_ = width;
    sheet_h_ = height;
    if (!EnsureLayer()) {
        grid_ = nullptr;   // recusada: não há operação aberta (InSession)
        return UiText::tr("a placa recusou a textura da camada");
    }
    uploaded_.clear();
    before_ = grid.ShareTiles();
    ahead_.clear();
    pending_ = Box{};
    stamp_ = 0;
    resident_ = false;
    return QString();
}

bool LayerSession::EnsureLayer() {
    if (layer_target_ && layer_w_ == sheet_w_ && layer_h_ == sheet_h_) {
        return true;
    }
    held_.clear();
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
            const uint64_t key = SparseGrid::MakeKey(tx, ty);
            const auto held = held_.find(key);
            if (held != held_.end() && held->second == before_.SharedTile(key)) {
                continue;   // ficou na placa desde o traço anterior e ninguém mexeu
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
    if (!is_new && slot->second.landed) {
        slot->second = region;   // o que havia antes já voltou: só este trecho está à frente
    } else if (!is_new) {
        slot->second.x0 = std::min(slot->second.x0, region.x0);
        slot->second.y0 = std::min(slot->second.y0, region.y0);
        slot->second.x1 = std::max(slot->second.x1, region.x1);
        slot->second.y1 = std::max(slot->second.y1, region.y1);
        slot->second.tile = region.tile;
    }
    slot->second.stamp = stamp_;
}

void LayerSession::StampDone() {
    ++stamp_;
    if (resident_) {
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_.Id());
        Settings::CountReadback(landing_.Step(gl_, ahead_, stamp_, false));
    }
}

size_t LayerSession::LandStep() {
    if (!MakeCurrent()) {
        return TilesAway();
    }
    ++stamp_;   // o que for riscado depois da encomenda se distingue dela
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_.Id());
    Settings::CountReadback(landing_.Step(gl_, ahead_, stamp_, true));
    return TilesAway();
}

size_t LayerSession::TilesAway() const noexcept {
    return static_cast<size_t>(
        std::count_if(ahead_.begin(), ahead_.end(), [](const auto& entry) { return !entry.second.landed; }));
}

bool LayerSession::IsTileHome(int32_t tx, int32_t ty) const noexcept {
    const auto it = ahead_.find(TileKey(tx, ty));
    return it == ahead_.end() || it->second.landed;
}

void LayerSession::Flush() {
    if (pending_.Empty() || !MakeCurrent()) {
        return;
    }
    landing_.Finish(ahead_);
    copy_list_.clear();
    for (const auto& [key, region] : ahead_) {
        if (!region.landed) {
            copy_list_.push_back(&region);
        }
    }
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_.Id());
    Settings::CountReadback(readback_.Read(gl_, copy_list_));
    for (const TileRegion* region : copy_list_) {
        region->tile->MarkDirty();
    }
    ahead_.clear();
    pending_ = Box{};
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
        stroke_view_->End();
        resident_ = false;
    }
    before_.Clear();
    for (const uint64_t key : uploaded_) {
        // Ladrilho que não existe na grade fica de fora: podado, a textura dele pode ter cor sob alfa 0.
        if (TilePtr tile = grid_ ? grid_->SharedTile(key) : nullptr) {
            held_[key] = std::move(tile);
        } else {
            held_.erase(key);
        }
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
    readback_.Reset();
    landing_.Reset();
    held_.clear();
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
