#include "gpu_tile_landing.hpp"

#if QT_CONFIG(opengl)
#include "gpu_layer_session.hpp"

#include <algorithm>

namespace Draw::Gpu {

namespace {

// Carimbos sem encostar no ladrilho para ele contar como deixado para trás. Trazer antes seria trazer
// duas vezes: os carimbos seguidos se sobrepõem quase inteiros.
constexpr uint32_t kQuietStamps = 4;
// Durante o traço, menos que isto não vale um bloco: a volta de poucos ladrilhos não se sente.
constexpr size_t kMinTilesMidStroke = 16;
constexpr GLuint64 kLongestWaitNs = 5'000'000'000;

} // namespace

size_t TileLanding::Step(QOpenGLExtraFunctions* gl, AheadMap& ahead, uint32_t stamp, bool stroke_over) {
    gl_ = gl;
    owner_ = QOpenGLContext::currentContext();
    size_t ordered = 0;
    for (Slot& slot : slots_) {
        if (Collect(slot, ahead, false)) {
            ordered += Order(slot, ahead, stamp, stroke_over);
        }
    }
    return ordered;
}

void TileLanding::Finish(AheadMap& ahead) {
    for (Slot& slot : slots_) {
        Collect(slot, ahead, true);
    }
}

bool TileLanding::OnTheWay(uint64_t key, uint32_t stamp) const noexcept {
    return std::any_of(slots_.begin(), slots_.end(), [&](const Slot& slot) {
        return std::any_of(slot.items.begin(), slot.items.end(),
                           [&](const Item& item) { return item.key == key && item.stamp == stamp; });
    });
}

size_t TileLanding::Order(Slot& slot, const AheadMap& ahead, uint32_t stamp, bool stroke_over) {
    size_t bytes = 0;
    std::vector<Item> items;
    for (const auto& [key, region] : ahead) {
        const bool left_behind = stroke_over || stamp - region.stamp >= kQuietStamps;
        if (region.landed || !left_behind || OnTheWay(key, region.stamp)) {
            continue;
        }
        items.push_back(Item{key, region.stamp, bytes});
        bytes += RegionBytes(region);
        if (items.size() == kSlotTiles) {
            break;
        }
    }
    if (items.empty() || (!stroke_over && items.size() < kMinTilesMidStroke)) {
        return 0;
    }
    if (slot.buffer == 0) {
        gl_->glGenBuffers(1, &slot.buffer);
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.buffer);
    if (slot.capacity < bytes) {
        gl_->glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_STREAM_READ);
        slot.capacity = bytes;
    }
    for (const Item& item : items) {
        const TileRegion& r = ahead.at(item.key);
        gl_->glReadPixels(r.x0, r.y0, r.x1 - r.x0 + 1, r.y1 - r.y0 + 1, GL_RGBA, GL_UNSIGNED_BYTE,
                          reinterpret_cast<void*>(item.offset));
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    slot.arrived = gl_->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    gl_->glFlush();   // sem isto a marca podia nunca ser alcançada
    slot.items = std::move(items);
    return bytes;
}

bool TileLanding::Collect(Slot& slot, AheadMap& ahead, bool wait) {
    if (slot.items.empty()) {
        return true;
    }
    if (slot.arrived != nullptr) {
        const GLenum state =
            gl_->glClientWaitSync(slot.arrived, GL_SYNC_FLUSH_COMMANDS_BIT, wait ? kLongestWaitNs : GLuint64{0});
        if (state == GL_TIMEOUT_EXPIRED && !wait) {
            return false;
        }
        gl_->glDeleteSync(slot.arrived);
        slot.arrived = nullptr;
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.buffer);
    const auto* pixels = static_cast<const uint8_t*>(gl_->glMapBufferRange(
        GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(slot.capacity), GL_MAP_READ_BIT));
    if (pixels != nullptr) {
        // Só o que ninguém riscou desde a encomenda; o ladrilho é o de agora (pode ter sido trocado).
        std::vector<std::pair<TileRegion*, size_t>> current;
        current.reserve(slot.items.size());
        for (const Item& item : slot.items) {
            const auto it = ahead.find(item.key);
            if (it != ahead.end() && it->second.stamp == item.stamp) {
                current.emplace_back(&it->second, item.offset);
            }
        }
        const int count = static_cast<int>(current.size());
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) if(count >= kParallelCopyMinTiles)
#endif
        for (int i = 0; i < count; ++i) {
            const auto& [region, offset] = current[static_cast<size_t>(i)];
            CopyToTile(*region, pixels + offset);
        }
        // Se o bloco se perdeu no caminho, os ladrilhos seguem atrasados e voltam por outro.
        if (gl_->glUnmapBuffer(GL_PIXEL_PACK_BUFFER) == GL_TRUE) {
            for (const auto& [region, offset] : current) {
                region->tile->MarkDirty();
                region->landed = true;
            }
        }
    }
    gl_->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    slot.items.clear();
    return true;
}

void TileLanding::Reset() noexcept {
    const bool current = gl_ != nullptr && owner_ != nullptr && QOpenGLContext::currentContext() == owner_;
    for (Slot& slot : slots_) {
        if (current && slot.arrived != nullptr) {
            gl_->glDeleteSync(slot.arrived);
        }
        if (current && slot.buffer != 0) {
            gl_->glDeleteBuffers(1, &slot.buffer);
        }
        slot = Slot{};
    }
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
