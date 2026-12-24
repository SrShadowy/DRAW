#include "gpu_tile_textures.hpp"
#include "tile_reduction.hpp"

#if QT_CONFIG(opengl)

#include "../gpu/gpu_memory_policy.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <algorithm>
#include <functional>
#include <thread>
#include <utility>

namespace Draw {

namespace {

// Espalha o endereço do documento pelos bits da chave de posição (constante de Fibonacci de 64 bits).
constexpr uint64_t kPlaceHashMix = 0x9E3779B97F4A7C15ull;

// UploadReduced: ladrilhos reduzidos por vez (limita a memória do rascunho) e quando dividir entre threads.
constexpr size_t kReduceBlockTiles = 256;
constexpr int kParallelReduceMinTiles = 8;
constexpr int kMaxReduceThreads = 8;

[[nodiscard]] uint64_t TextureBytes(int reduction) noexcept {
    const auto side = static_cast<uint64_t>(ReducedTileSide(Tile::SIZE, reduction));
    return side * side * Gpu::kBytesPerPixel * Gpu::kMipBytesNumerator / Gpu::kMipBytesDenominator;
}

} // namespace

uint64_t GpuTileTextures::PlaceKey(const Canvas& canvas, int32_t tx, int32_t ty) noexcept {
    return MakeTileKey(tx, ty) ^ (std::hash<const Canvas*>{}(&canvas) * kPlaceHashMix);
}

bool GpuTileTextures::Touch(uint64_t place, int reduction) {
    const auto held = textures_.find(place);
    if (held == textures_.end()) {
        return false;
    }
    held->second.last_frame = frame_;
    return held->second.reduction <= reduction;
}

bool GpuTileTextures::IsCurrent(uint64_t place, const QImage& tile_image, int reduction) const {
    const auto held = textures_.find(place);
    return held != textures_.end() && held->second.id && held->second.reduction <= reduction &&
           held->second.image_key == tile_image.cacheKey();
}

void GpuTileTextures::Upload(uint64_t place, const QImage& tile_image, int reduction, const void* pixels) {
    TileTexture& texture = textures_[place];
    if (!texture.id && !spare_.empty()) {
        texture = std::move(spare_.back());
        spare_.pop_back();
    }
    if (!texture.id) {
        GLuint name = 0;
        gl_->glGenTextures(1, &name);
        texture.id.Reset(gl_, name);
        texture.reduction = kNoStorage;
    }
    gl_->glBindTexture(GL_TEXTURE_2D, texture.id.Id());
    const int side = ReducedTileSide(Tile::SIZE, reduction);
    if (texture.reduction == kNoStorage) {
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (texture.reduction != reduction) {
        gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, side, side, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    } else {
        gl_->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side, side, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    }
    gl_->glGenerateMipmap(GL_TEXTURE_2D);
    texture.reduction = reduction;
    texture.image_key = tile_image.cacheKey();
    texture.last_frame = frame_;
    Gpu::Settings::CountUploadedTiles(Gpu::Front::View, 1);
}

GLuint GpuTileTextures::TextureFor(uint64_t place, const QImage& tile_image, int reduction) {
    if (!IsCurrent(place, tile_image, reduction)) {
        if (reduction == 0) {
            Upload(place, tile_image, reduction, tile_image.constBits());
        } else {
            UploadReduced({VisibleTile{place, &tile_image}}, reduction);
        }
    }
    TileTexture& texture = textures_[place];
    texture.last_frame = frame_;
    return texture.id.Id();
}

void GpuTileTextures::UploadReduced(const std::vector<VisibleTile>& tiles, int reduction) {
    if (reduction == 0) {
        return;
    }
    std::vector<VisibleTile> changed;
    for (const VisibleTile& tile : tiles) {
        if (!IsCurrent(tile.place, *tile.image, reduction)) {
            changed.push_back(tile);
        }
    }
    const size_t side = static_cast<size_t>(ReducedTileSide(Tile::SIZE, reduction));
    const size_t pixels = side * side;
    std::vector<uint32_t> reduced(std::min(changed.size(), kReduceBlockTiles) * pixels);
    for (size_t first = 0; first < changed.size(); first += kReduceBlockTiles) {
        const int count = static_cast<int>(std::min(kReduceBlockTiles, changed.size() - first));
#if defined(_OPENMP)
        static const int threads =
            std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, kMaxReduceThreads);
    #pragma omp parallel for schedule(static) num_threads(threads) if(count >= kParallelReduceMinTiles)
#endif
        for (int i = 0; i < count; ++i) {
            const size_t at = static_cast<size_t>(i);
            ReduceTile(reinterpret_cast<const uint32_t*>(changed[first + at].image->constBits()), Tile::SIZE,
                       reduction, reduced.data() + at * pixels);
        }
        for (int i = 0; i < count; ++i) {
            const VisibleTile& tile = changed[first + static_cast<size_t>(i)];
            Upload(tile.place, *tile.image, reduction, reduced.data() + static_cast<size_t>(i) * pixels);
        }
    }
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
            spare_.push_back(std::move(it->second));
        }
        it = textures_.erase(it);
    }
}

uint64_t GpuTileTextures::Bytes(size_t missing, int reduction) const noexcept {
    uint64_t held = 0;
    for (const auto& [place, texture] : textures_) {
        held += TextureBytes(texture.reduction);
    }
    uint64_t spare = 0;
    for (const TileTexture& texture : spare_) {
        spare += TextureBytes(texture.reduction);
    }
    return held + std::max(spare, missing * TextureBytes(reduction));
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
