#include "brush_tip.hpp"
#include "brush_builtin_tips.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>

namespace Draw {

namespace {

constexpr int kOpaqueAlphaThreshold = 250;
constexpr int kMinVisibleAlpha = 10;
constexpr int kWhiteTipLumThreshold = 180;

std::atomic<BrushTip::ImageFileLoaderFn> g_image_file_loader{nullptr};

int ComputeGrayBt601(uint8_t r, uint8_t g, uint8_t b) noexcept {
    return (static_cast<int>(r) * 11 + static_cast<int>(g) * 16 + static_cast<int>(b) * 5) / 32;
}

std::vector<uint8_t> DownsampleRgba8Bilinear(const uint8_t* src, int src_w, int src_h, int dst_w, int dst_h) {
    std::vector<uint8_t> out(static_cast<size_t>(dst_w) * static_cast<size_t>(dst_h) * 4u, 0);
    const double scale_x = static_cast<double>(src_w) / static_cast<double>(dst_w);
    const double scale_y = static_cast<double>(src_h) / static_cast<double>(dst_h);

    for (int y = 0; y < dst_h; ++y) {
        const double sy = std::clamp((static_cast<double>(y) + 0.5) * scale_y - 0.5, 0.0, static_cast<double>(src_h - 1));
        const int y0 = static_cast<int>(sy);
        const int y1 = std::min(y0 + 1, src_h - 1);
        const double wy = sy - y0;

        for (int x = 0; x < dst_w; ++x) {
            const double sx = std::clamp((static_cast<double>(x) + 0.5) * scale_x - 0.5, 0.0, static_cast<double>(src_w - 1));
            const int x0 = static_cast<int>(sx);
            const int x1 = std::min(x0 + 1, src_w - 1);
            const double wx = sx - x0;

            const size_t i00 = (static_cast<size_t>(y0) * static_cast<size_t>(src_w) + static_cast<size_t>(x0)) * 4u;
            const size_t i10 = (static_cast<size_t>(y0) * static_cast<size_t>(src_w) + static_cast<size_t>(x1)) * 4u;
            const size_t i01 = (static_cast<size_t>(y1) * static_cast<size_t>(src_w) + static_cast<size_t>(x0)) * 4u;
            const size_t i11 = (static_cast<size_t>(y1) * static_cast<size_t>(src_w) + static_cast<size_t>(x1)) * 4u;
            const size_t dst_i = (static_cast<size_t>(y) * static_cast<size_t>(dst_w) + static_cast<size_t>(x)) * 4u;

            for (size_t c = 0; c < 4u; ++c) {
                const double top = src[i00 + c] + wx * (src[i10 + c] - src[i00 + c]);
                const double bot = src[i01 + c] + wx * (src[i11 + c] - src[i01 + c]);
                out[dst_i + c] = static_cast<uint8_t>(std::clamp(std::lround(top + wy * (bot - top)), 0L, 255L));
            }
        }
    }
    return out;
}

} // namespace

BrushTip::BrushTip(int width, int height, std::string name)
    : width_(width), height_(height), name_(std::move(name)) {
    mask_.resize(static_cast<size_t>(std::max(0, width_ * height_)), 0);
}

double BrushTip::Sample(double u, double v) const noexcept {
    const std::vector<uint8_t>& mask = Mask();
    if (width_ <= 0 || height_ <= 0 || mask.empty()) {
        return 0.0;
    }

    const double fx = (u * 0.5 + 0.5) * (width_ - 1);
    const double fy = (v * 0.5 + 0.5) * (height_ - 1);

    if (fx < 0.0 || fx > (width_ - 1) || fy < 0.0 || fy > (height_ - 1)) {
        return 0.0;
    }

    const int x0 = static_cast<int>(fx);
    const int y0 = static_cast<int>(fy);
    const int x1 = std::min(x0 + 1, width_ - 1);
    const int y1 = std::min(y0 + 1, height_ - 1);

    const double wx = fx - x0;
    const double wy = fy - y0;

    const double v00 = mask[static_cast<size_t>(y0) * static_cast<size_t>(width_) + static_cast<size_t>(x0)];
    const double v10 = mask[static_cast<size_t>(y0) * static_cast<size_t>(width_) + static_cast<size_t>(x1)];
    const double v01 = mask[static_cast<size_t>(y1) * static_cast<size_t>(width_) + static_cast<size_t>(x0)];
    const double v11 = mask[static_cast<size_t>(y1) * static_cast<size_t>(width_) + static_cast<size_t>(x1)];

    const double top = v00 + wx * (v10 - v00);
    const double bot = v01 + wx * (v11 - v01);
    return (top + wy * (bot - top)) * (1.0 / 255.0);
}

void BrushTip::SetImageFileLoader(ImageFileLoaderFn loader) noexcept {
    g_image_file_loader.store(loader, std::memory_order_release);
}

std::shared_ptr<BrushTip> BrushTip::FromMask(int width, int height, std::vector<uint8_t> mask, std::string name) {
    if (width <= 0 || height <= 0) {
        return nullptr;
    }
    const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (mask.size() < expected) {
        return nullptr;
    }
    mask.resize(expected);
    auto tip = std::make_shared<BrushTip>(width, height, std::move(name));
    tip->mask_ = std::move(mask);
    return tip;
}

std::shared_ptr<BrushTip> BrushTip::FromDeferred(int width, int height, uint64_t content_key, OpenMaskFn open) {
    if (width <= 0 || height <= 0 || !open) {
        return nullptr;
    }
    auto tip = std::make_shared<BrushTip>(0, 0);   // sem reservar a máscara
    tip->width_ = width;
    tip->height_ = height;
    tip->content_key_ = content_key;
    tip->open_ = std::move(open);
    tip->deferred_.store(true, std::memory_order_release);
    return tip;
}

void BrushTip::OpenDeferred() const noexcept {
    const std::lock_guard<std::mutex> lock(open_mutex_);
    if (!deferred_.load(std::memory_order_acquire)) {
        return;   // outra thread abriu enquanto esta esperava
    }
    mask_ = open_();
    if (mask_.size() != MemoryBytes()) {
        mask_.assign(MemoryBytes(), 0);
        failed_.store(true, std::memory_order_release);
    }
    open_ = nullptr;
    deferred_.store(false, std::memory_order_release);
}

std::shared_ptr<BrushTip> BrushTip::FromRgba8(
    const uint8_t* rgba,
    int width,
    int height,
    const std::string& name,
    int max_dimension) {
    if (!rgba || width <= 0 || height <= 0) {
        return nullptr;
    }

    const uint8_t* src = rgba;
    int w = width;
    int h = height;
    std::vector<uint8_t> scaled_buf;

    if (max_dimension > 0 && (w > max_dimension || h > max_dimension)) {
        const double ratio = std::min(
            static_cast<double>(max_dimension) / static_cast<double>(w),
            static_cast<double>(max_dimension) / static_cast<double>(h));
        const int dst_w = std::max(1, static_cast<int>(std::lround(w * ratio)));
        const int dst_h = std::max(1, static_cast<int>(std::lround(h * ratio)));
        scaled_buf = DownsampleRgba8Bilinear(src, w, h, dst_w, dst_h);
        src = scaled_buf.data();
        w = dst_w;
        h = dst_h;
    }

    auto tip = std::make_shared<BrushTip>(w, h, name);
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);

    int non_trans_count = 0;
    int64_t lum_sum = 0;
    bool has_transparent_pixels = false;

    for (size_t i = 0; i < total; ++i) {
        const size_t p = i * 4u;
        const int a = src[p + 3];
        if (a < kOpaqueAlphaThreshold) {
            has_transparent_pixels = true;
        }
        if (a > kMinVisibleAlpha) {
            ++non_trans_count;
            lum_sum += ComputeGrayBt601(src[p + 0], src[p + 1], src[p + 2]);
        }
    }

    const bool is_white_on_trans = has_transparent_pixels && non_trans_count > 0 &&
                                   (lum_sum / non_trans_count) > kWhiteTipLumThreshold;

    for (size_t i = 0; i < total; ++i) {
        const size_t p = i * 4u;
        const int a = src[p + 3];
        const int gray = ComputeGrayBt601(src[p + 0], src[p + 1], src[p + 2]);

        uint8_t val = 0;
        if (has_transparent_pixels) {
            if (is_white_on_trans) {
                val = static_cast<uint8_t>(a);
            } else {
                val = static_cast<uint8_t>((a * (255 - gray)) / 255);
            }
        } else {
            val = static_cast<uint8_t>(255 - gray);
        }
        tip->mask_[i] = val;
    }

    return tip;
}

std::shared_ptr<BrushTip> BrushTip::FromFile(const std::string& file_path, int max_dimension) {
    if (file_path.empty()) {
        return nullptr;
    }
    if (file_path.starts_with(kBuiltinTipPrefix)) {
        return BuiltinBrushTip(file_path);
    }
    const ImageFileLoaderFn loader = g_image_file_loader.load(std::memory_order_acquire);
    if (!loader) {
        return nullptr;
    }
    return loader(file_path, max_dimension);
}

} // namespace Draw
