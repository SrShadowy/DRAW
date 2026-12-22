#include "gpu_selection_mask.hpp"

#if QT_CONFIG(opengl)

#include "../../core/selection/selection.hpp"

#include <algorithm>

namespace Draw::Gpu {

int64_t SelectionMask::BytesFor(const Selection& selection, int32_t width, int32_t height) noexcept {
    return selection.Kind() == SelectionKind::Mask ? int64_t{width} * height : int64_t{};
}

uint64_t SelectionMask::TextureBytes() const noexcept {
    return texture_ != 0 ? static_cast<uint64_t>(width_) * height_ : uint64_t{};
}

bool SelectionMask::Prepare(Context& context, const Selection& selection, int32_t width, int32_t height) {
    context_ = &context;
    selection_ = &selection;
    const RectI& bounds = selection.Bounds();
    bounds_ = Box{bounds.x0, bounds.y0, bounds.x1, bounds.y1};
    if (selection.Kind() != SelectionKind::Mask) {
        // Seleção retangular/nula não usa a textura: solta a máscara antiga para não segurar
        // memória de vídeo à toa nem deixar a textura velha pendurada no próximo traço.
        if (texture_ != 0) {
            QOpenGLExtraFunctions* gl = context.Gl();
            gl->glDeleteTextures(1, &texture_);
            texture_ = 0;
        }
        width_ = 0;
        height_ = 0;
        uploaded_.clear();
        revision_ = 0;
        shape_ = selection.HasSelection() ? SelectionShape::Rect : SelectionShape::None;
        return true;
    }
    shape_ = SelectionShape::Mask;
    QOpenGLExtraFunctions* gl = context.Gl();
    const bool same_sheet = texture_ != 0 && width_ == width && height_ == height;
    if (!same_sheet) {
        if (texture_ != 0) {
            gl->glDeleteTextures(1, &texture_);
        }
        texture_ = context.MakeTexture(GL_R8, width, height, GL_RED, GL_UNSIGNED_BYTE, nullptr, false);
        width_ = width;
        height_ = height;
    }
    // Outra seleção (ou a mesma, editada): o que está na placa não vale mais.
    if (!same_sheet || revision_ != selection.Revision()) {
        uploaded_.clear();
        revision_ = selection.Revision();
    }
    return texture_ != 0;
}

void SelectionMask::Drop() {
    if (texture_ != 0 && context_ != nullptr) {
        context_->Gl()->glDeleteTextures(1, &texture_);
    }
    texture_ = 0;
    width_ = height_ = 0;
    uploaded_.clear();
    shape_ = SelectionShape::None;
}

void SelectionMask::UploadTiles(const Box& box) {
    if (shape_ != SelectionShape::Mask || texture_ == 0) {
        return;
    }
    const SparseGrid& mask = selection_->MaskGrid();
    QOpenGLExtraFunctions* gl = context_->Gl();
    tile_alpha_.resize(static_cast<size_t>(Tile::SIZE) * Tile::SIZE);
    gl->glBindTexture(GL_TEXTURE_2D, texture_);
    gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, Tile::SIZE);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int32_t ty = box.y0 / Tile::SIZE; ty * Tile::SIZE < box.y1; ++ty) {
        for (int32_t tx = box.x0 / Tile::SIZE; tx * Tile::SIZE < box.x1; ++tx) {
            if (!uploaded_.insert(TileKey(tx, ty)).second) {
                continue;
            }
            const Tile* tile = mask.GetTile(tx, ty);
            if (tile) {
                const Color32* pixels = tile->Data();
                for (size_t i = 0; i < tile_alpha_.size(); ++i) {
                    tile_alpha_[i] = pixels[i].a;
                }
            } else {
                std::fill(tile_alpha_.begin(), tile_alpha_.end(), uint8_t{});
            }
            const int32_t width = std::min<int32_t>(Tile::SIZE, width_ - tx * Tile::SIZE);
            const int32_t height = std::min<int32_t>(Tile::SIZE, height_ - ty * Tile::SIZE);
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, tx * Tile::SIZE, ty * Tile::SIZE, width, height, GL_RED,
                                GL_UNSIGNED_BYTE, tile_alpha_.data());
        }
    }
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
