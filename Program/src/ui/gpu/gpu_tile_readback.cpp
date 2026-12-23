#include "gpu_tile_readback.hpp"

#if QT_CONFIG(opengl)
#include "gpu_layer_session.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Draw::Gpu {

namespace {

int32_t RegionWidth(const TileRegion& region) noexcept { return region.x1 - region.x0 + 1; }
int32_t RegionHeight(const TileRegion& region) noexcept { return region.y1 - region.y0 + 1; }

size_t RegionBytes(const TileRegion& region) noexcept {
    return static_cast<size_t>(RegionWidth(region)) * RegionHeight(region) * kBytesPerPixel;
}

Color32* FirstPixel(const TileRegion& region) noexcept {
    return region.tile->Data() + static_cast<size_t>(region.y0 - region.ty * Tile::SIZE) * Tile::SIZE +
           (region.x0 - region.tx * Tile::SIZE);
}

void CopyToTile(const TileRegion& region, const uint8_t* from) noexcept {
    const size_t row_bytes = static_cast<size_t>(RegionWidth(region)) * kBytesPerPixel;
    Color32* to = FirstPixel(region);
    for (int32_t y = region.y0; y <= region.y1; ++y) {
        std::memcpy(to, from, row_bytes);
        from += row_bytes;
        to += Tile::SIZE;
    }
}

} // namespace

size_t TileReadback::Read(QOpenGLExtraFunctions* gl, const std::vector<const TileRegion*>& regions) {
    gl_ = gl;
    owner_ = QOpenGLContext::currentContext();
    offsets_.resize(regions.size());
    size_t total = 0;
    size_t turn = 0;
    for (size_t first = 0; first < regions.size();) {
        size_t bytes = 0;
        size_t last = first;
        while (last < regions.size() && bytes + RegionBytes(*regions[last]) <= kSlotBytes) {
            offsets_[last] = bytes;
            bytes += RegionBytes(*regions[last]);
            ++last;
        }
        Slot& slot = slots_[turn++ % kSlots];
        Drain(slot, regions);
        slot.first = first;
        slot.last = last;
        Issue(slot, regions, bytes);
        total += bytes;
        first = last;
    }
    for (Slot& slot : slots_) {
        Drain(slot, regions);
    }
    return total;
}

void TileReadback::Issue(Slot& slot, const std::vector<const TileRegion*>& regions, size_t bytes) {
    if (slot.buffer == 0) {
        gl_->glGenBuffers(1, &slot.buffer);
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.buffer);
    if (slot.capacity < bytes) {
        gl_->glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_STREAM_READ);
        slot.capacity = bytes;
    }
    for (size_t i = slot.first; i < slot.last; ++i) {
        const TileRegion& region = *regions[i];
        gl_->glReadPixels(region.x0, region.y0, RegionWidth(region), RegionHeight(region), GL_RGBA,
                          GL_UNSIGNED_BYTE, reinterpret_cast<void*>(offsets_[i]));
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl_->glFlush();   // a placa começa já, enquanto o outro bloco é esvaziado
}

void TileReadback::Drain(Slot& slot, const std::vector<const TileRegion*>& regions) {
    if (slot.first == slot.last) {
        return;
    }
    const int first = static_cast<int>(slot.first);
    const int last = static_cast<int>(slot.last);
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.buffer);
    const auto* pixels = static_cast<const uint8_t*>(gl_->glMapBufferRange(
        GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(slot.capacity), GL_MAP_READ_BIT));
    bool arrived = pixels != nullptr;
    if (arrived) {
        // Um ladrilho não depende do outro: a ordem não muda o resultado.
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) if(last - first >= kParallelCopyMinTiles)
#endif
        for (int i = first; i < last; ++i) {
            CopyToTile(*regions[static_cast<size_t>(i)], pixels + offsets_[static_cast<size_t>(i)]);
        }
        arrived = gl_->glUnmapBuffer(GL_PIXEL_PACK_BUFFER) == GL_TRUE;
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (!arrived) {
        // Sem memória para o bloco, ou ele se perdeu: a camada ainda está na placa, então os mesmos
        // trechos vão direto para os ladrilhos. O bloco é refeito na próxima volta.
        gl_->glDeleteBuffers(1, &slot.buffer);
        slot.buffer = 0;
        slot.capacity = 0;
        gl_->glPixelStorei(GL_PACK_ROW_LENGTH, Tile::SIZE);
        for (size_t i = slot.first; i < slot.last; ++i) {
            const TileRegion& region = *regions[i];
            gl_->glReadPixels(region.x0, region.y0, RegionWidth(region), RegionHeight(region), GL_RGBA,
                              GL_UNSIGNED_BYTE, FirstPixel(region));
        }
        gl_->glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    }
    slot.first = slot.last = 0;
}

void TileReadback::Reset() noexcept {
    const bool current = gl_ != nullptr && owner_ != nullptr && QOpenGLContext::currentContext() == owner_;
    for (Slot& slot : slots_) {
        if (current && slot.buffer != 0) {
            gl_->glDeleteBuffers(1, &slot.buffer);
        }
        slot = Slot{};
    }
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
