#include "gpu_tile_textures.hpp"

#if QT_CONFIG(opengl)

#include "../gpu/gpu_memory_policy.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace Draw {

namespace {

// Espalha o endereço do documento pelos bits da chave de posição (constante de Fibonacci de 64 bits).
constexpr uint64_t kPlaceHashMix = 0x9E3779B97F4A7C15ull;

} // namespace

uint64_t GpuTileTextures::PlaceKey(const Canvas& canvas, int32_t tx, int32_t ty) noexcept {
    return MakeTileKey(tx, ty) ^ (std::hash<const Canvas*>{}(&canvas) * kPlaceHashMix);
}

bool GpuTileTextures::Touch(uint64_t place) {
    const auto held = textures_.find(place);
    if (held == textures_.end()) {
        return false;
    }
    held->second.last_frame = frame_;
    return true;
}

GLuint GpuTileTextures::TextureFor(uint64_t place, const QImage& tile_image) {
    TileTexture& texture = textures_[place];
    texture.last_frame = frame_;
    const bool is_new = !texture.id;
    if (!is_new && texture.image_key == tile_image.cacheKey()) {
        return texture.id.Id();
    }
    if (is_new && spare_.empty()) {
        GLuint name = 0;
        gl_->glGenTextures(1, &name);
        texture.id.Reset(gl_, name);
    } else if (is_new) {
        texture.id = std::move(spare_.back());
        spare_.pop_back();
    }
    gl_->glBindTexture(GL_TEXTURE_2D, texture.id.Id());
    if (is_new) {
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Tile::SIZE, Tile::SIZE, 0, GL_BGRA, GL_UNSIGNED_BYTE,
                          tile_image.constBits());
    } else {
        gl_->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Tile::SIZE, Tile::SIZE, GL_BGRA, GL_UNSIGNED_BYTE,
                             tile_image.constBits());
    }
    static const bool tmp_skip = qEnvironmentVariableIsSet("TMP_NOMIP");
    if (tmp_skip) gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); else gl_->glGenerateMipmap(GL_TEXTURE_2D);
    texture.image_key = tile_image.cacheKey();
    Gpu::Settings::CountUploadedTiles(Gpu::Front::View, 1);
    return texture.id.Id();
}

void GpuTileTextures::DropUnused() {
    for (auto it = textures_.begin(); it != textures_.end();) {
        if (it->second.last_frame == frame_) {
            ++it;
            continue;
        }
        it = textures_.erase(it);
    }
    spare_.clear();
}

void GpuTileTextures::DropAll() {
    BeginFrame();   // nada foi usado neste quadro
    DropUnused();
}

void GpuTileTextures::DropStale() {
    for (auto it = textures_.begin(); it != textures_.end();) {
        if (frame_ - it->second.last_frame < Gpu::kTileStaleFrames) {
            ++it;
            continue;
        }
        if (spare_.size() < Gpu::kMaxSpareTileTextures) {
            spare_.push_back(std::move(it->second.id));
        }
        it = textures_.erase(it);
    }
}

uint64_t GpuTileTextures::Bytes(size_t missing) const noexcept {
    const uint64_t count = textures_.size() + std::max<uint64_t>(spare_.size(), missing);
    return count * Tile::BYTE_SIZE * Gpu::kMipBytesNumerator / Gpu::kMipBytesDenominator;
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
