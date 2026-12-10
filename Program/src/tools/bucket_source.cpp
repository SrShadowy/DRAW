#include "bucket_source.hpp"

namespace Draw {

namespace {

[[nodiscard]] bool HasReferenceLayer(const Canvas& canvas) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->IsReference() && layer->Type() != LayerType::Folder) {
            return true;
        }
    }
    return false;
}

} // namespace

BucketSource BucketDetectionSource::Resolve(const Canvas& canvas, BucketSource requested) noexcept {
    if (requested == BucketSource::ReferenceLayers && !HasReferenceLayer(canvas)) {
        return BucketSource::CurrentLayer;
    }
    return requested;
}

BucketDetectionSource::BucketDetectionSource(const Canvas& canvas, BucketSource requested)
    : canvas_(canvas), effective_(Resolve(canvas, requested)) {
    if (effective_ == BucketSource::AllVisible) {
        accept_ = [](const Layer&) { return true; };
    } else if (effective_ == BucketSource::ReferenceLayers) {
        accept_ = [](const Layer& layer) { return layer.IsReference(); };
    }
}

const Color32* BucketDetectionSource::TileData(int32_t tx, int32_t ty) {
    if (effective_ == BucketSource::CurrentLayer) {
        const Layer* layer = canvas_.ActiveLayer();
        const Tile* tile = layer ? layer->Grid().GetTile(tx, ty) : nullptr;
        return tile ? tile->Data() : nullptr;
    }
    const uint64_t key = SparseGrid::MakeKey(tx, ty);
    auto it = composed_.find(key);
    if (it == composed_.end()) {
        std::vector<Color32> pixels(Tile::PIXEL_COUNT);
        if (!Renderer::ComposeTileStraight(canvas_, tx, ty, accept_, refs_, pixels.data())) {
            pixels.clear();
        }
        it = composed_.emplace(key, std::move(pixels)).first;
    }
    return it->second.empty() ? nullptr : it->second.data();
}

Color32 BucketDetectionSource::Pixel(int32_t x, int32_t y) {
    const Color32* data = TileData(x >> 8, y >> 8);
    if (!data) {
        return Color32::Transparent();
    }
    return data[static_cast<size_t>(y & Tile::COORD_MASK) * Tile::SIZE + static_cast<size_t>(x & Tile::COORD_MASK)];
}

} // namespace Draw
