#include "image_scale.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Draw {

namespace {

constexpr int kChannels = 4;
constexpr int kAlpha = 3;
constexpr float kMaxChannel = 255.0f;
constexpr double kCubicRadius = 2.0;
// Linhas novas por tarefa: cada tarefa reaproveita as linhas já reduzidas na horizontal.
constexpr int32_t kRowsPerChunk = 32;

double CatmullRom(double x) noexcept {
    x = std::abs(x);
    if (x < 1.0) {
        return (1.5 * x - 2.5) * x * x + 1.0;
    }
    return x < kCubicRadius ? ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0 : 0.0;
}

// De quais pixels de origem sai cada pixel novo de um eixo, e com que peso (soma 1).
struct Axis {
    int32_t taps = 0;
    std::vector<int32_t> first;
    std::vector<float> weights;   // `taps` por pixel novo

    Axis(int32_t from, int32_t to) {
        const double ratio = static_cast<double>(from) / to;
        const double stretch = std::max(1.0, ratio);
        const double radius = kCubicRadius * stretch;
        taps = std::min(from, static_cast<int32_t>(std::ceil(radius * 2)) + 1);
        first.resize(static_cast<size_t>(to));
        weights.resize(static_cast<size_t>(to) * static_cast<size_t>(taps));
        std::vector<double> row(static_cast<size_t>(taps));
        for (int32_t i = 0; i < to; ++i) {
            const double center = (i + 0.5) * ratio - 0.5;
            const int32_t start = std::clamp(static_cast<int32_t>(std::ceil(center - radius)), 0, from - taps);
            double sum = 0;
            for (int32_t t = 0; t < taps; ++t) {
                row[static_cast<size_t>(t)] = CatmullRom((start + t - center) / stretch);
                sum += row[static_cast<size_t>(t)];
            }
            first[static_cast<size_t>(i)] = start;
            for (int32_t t = 0; t < taps; ++t) {
                weights[static_cast<size_t>(i) * static_cast<size_t>(taps) + static_cast<size_t>(t)] =
                    static_cast<float>(row[static_cast<size_t>(t)] / sum);
            }
        }
    }
    [[nodiscard]] const float* Weights(int32_t i) const noexcept {
        return weights.data() + static_cast<size_t>(i) * static_cast<size_t>(taps);
    }
};

// Uma linha de origem, pré-multiplicada e já com a largura nova.
void ShrinkRow(const uint8_t* src, int32_t from_width, const Axis& axis, std::vector<float>& premultiplied,
               float* out) {
    for (int32_t x = 0; x < from_width; ++x) {
        const uint8_t* p = src + static_cast<size_t>(x) * kChannels;
        float* m = premultiplied.data() + static_cast<size_t>(x) * kChannels;
        const float a = static_cast<float>(p[kAlpha]) / kMaxChannel;
        for (int c = 0; c < kAlpha; ++c) {
            m[c] = static_cast<float>(p[c]) * a;
        }
        m[kAlpha] = p[kAlpha];
    }
    for (size_t x = 0; x < axis.first.size(); ++x) {
        const float* m = premultiplied.data() + static_cast<size_t>(axis.first[x]) * kChannels;
        const float* w = axis.Weights(static_cast<int32_t>(x));
        float sum[kChannels] = {};
        for (int32_t t = 0; t < axis.taps; ++t, m += kChannels) {
            for (int c = 0; c < kChannels; ++c) {
                sum[c] += m[c] * w[t];
            }
        }
        std::copy_n(sum, kChannels, out + x * kChannels);
    }
}

void StoreRow(const std::vector<float>& sum, uint8_t* out) {
    for (size_t i = 0; i < sum.size(); i += kChannels) {
        // Os lóbulos da cúbica passam um pouco dos limites, na cor e no alfa por igual: a cor sai da
        // divisão pelo alfa de antes do corte, senão clareia junto da borda.
        const float a = sum[i + kAlpha];
        out[i + kAlpha] = static_cast<uint8_t>(std::clamp(a, 0.0f, kMaxChannel) + 0.5f);
        for (int c = 0; c < kAlpha; ++c) {
            const float color = a > 0.0f ? std::clamp(sum[i + c] * kMaxChannel / a, 0.0f, kMaxChannel) : 0.0f;
            out[i + c] = static_cast<uint8_t>(out[i + kAlpha] == 0 ? 0.0f : color + 0.5f);
        }
    }
}

} // namespace

RasterImageBuffer ScaleRgba(const RasterImageBuffer& image, int32_t width, int32_t height) {
    if (width == image.width && height == image.height) {
        return image;
    }
    RasterImageBuffer out;
    if (width <= 0 || height <= 0 || image.width <= 0 || image.height <= 0) {
        return out;
    }
    out.width = width;
    out.height = height;
    out.dpi = image.dpi;
    out.rgba8888.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * kChannels);
    const Axis across(image.width, width);
    const Axis down(image.height, height);
    const size_t row_floats = static_cast<size_t>(width) * kChannels;
    const size_t from_stride = static_cast<size_t>(image.width) * kChannels;
    const int32_t chunks = (height + kRowsPerChunk - 1) / kRowsPerChunk;

    #pragma omp parallel
    {
        // Anel com as linhas reduzidas que a janela vertical alcança: a memória não cresce com a imagem.
        std::vector<float> ring(row_floats * static_cast<size_t>(down.taps));
        std::vector<int32_t> held(static_cast<size_t>(down.taps));
        std::vector<float> premultiplied(from_stride);
        std::vector<float> sum(row_floats);
        #pragma omp for schedule(dynamic, 1)
        for (int32_t chunk = 0; chunk < chunks; ++chunk) {
            std::fill(held.begin(), held.end(), -1);
            const int32_t last = std::min(height, (chunk + 1) * kRowsPerChunk);
            for (int32_t y = chunk * kRowsPerChunk; y < last; ++y) {
                std::fill(sum.begin(), sum.end(), 0.0f);
                const float* w = down.Weights(y);
                for (int32_t t = 0; t < down.taps; ++t) {
                    const int32_t from = down.first[static_cast<size_t>(y)] + t;
                    const size_t slot = static_cast<size_t>(from % down.taps);
                    float* row = ring.data() + slot * row_floats;
                    if (held[slot] != from) {
                        ShrinkRow(image.rgba8888.data() + static_cast<size_t>(from) * from_stride, image.width, across,
                                  premultiplied, row);
                        held[slot] = from;
                    }
                    for (size_t i = 0; i < row_floats; ++i) {
                        sum[i] += row[i] * w[t];
                    }
                }
                StoreRow(sum, out.rgba8888.data() + static_cast<size_t>(y) * row_floats);
            }
        }
    }
    return out;
}

} // namespace Draw
