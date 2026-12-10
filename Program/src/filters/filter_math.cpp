#include "filter_math.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace Draw {

namespace {

struct PremulPixel {
    float pr = 0.0f;
    float pg = 0.0f;
    float pb = 0.0f;
    float a = 0.0f;
};

void RunHorizontalBlurPass(const Color32* src,
                             std::vector<PremulPixel>& temp,
                             int32_t width,
                             int32_t height,
                             const float* kernel_ptr,
                             int kernel_radius,
                             int kernel_size) {
    #pragma omp parallel
    {
        std::vector<PremulPixel> padded_row(static_cast<size_t>(width + 2 * kernel_radius));

        #pragma omp for schedule(static)
        for (int32_t y = 0; y < height; ++y) {
            const Color32* src_row = src + static_cast<size_t>(y) * width;
            PremulPixel* temp_row = temp.data() + static_cast<size_t>(y) * width;

            for (int32_t x = 0; x < width; ++x) {
                const Color32 p = src_row[x];
                const float a_f = static_cast<float>(p.a);
                padded_row[static_cast<size_t>(x + kernel_radius)] = PremulPixel{
                    static_cast<float>(p.r) * a_f,
                    static_cast<float>(p.g) * a_f,
                    static_cast<float>(p.b) * a_f,
                    a_f
                };
            }

            const PremulPixel left_edge = padded_row[static_cast<size_t>(kernel_radius)];
            const PremulPixel right_edge = padded_row[static_cast<size_t>(kernel_radius + width - 1)];
            for (int i = 0; i < kernel_radius; ++i) {
                padded_row[static_cast<size_t>(i)] = left_edge;
                padded_row[static_cast<size_t>(kernel_radius + width + i)] = right_edge;
            }

            const PremulPixel* in_ptr = padded_row.data();
            for (int32_t x = 0; x < width; ++x) {
                float sum_r = 0.0f;
                float sum_g = 0.0f;
                float sum_b = 0.0f;
                float sum_a = 0.0f;
                const PremulPixel* win = in_ptr + x;
                for (int i = 0; i < kernel_size; ++i) {
                    const float w = kernel_ptr[i];
                    sum_r += win[i].pr * w;
                    sum_g += win[i].pg * w;
                    sum_b += win[i].pb * w;
                    sum_a += win[i].a * w;
                }
                temp_row[x] = PremulPixel{sum_r, sum_g, sum_b, sum_a};
            }
        }
    }
}

void RunVerticalBlurPass(const std::vector<PremulPixel>& temp,
                           Color32* dst,
                           int32_t width,
                           int32_t height,
                           const float* kernel_ptr,
                           int kernel_radius) {
    #pragma omp parallel
    {
        std::vector<PremulPixel> row_acc(static_cast<size_t>(width));

        #pragma omp for schedule(static)
        for (int32_t y = 0; y < height; ++y) {
            Color32* dst_row = dst + static_cast<size_t>(y) * width;
            std::fill(row_acc.begin(), row_acc.end(), PremulPixel{0.0f, 0.0f, 0.0f, 0.0f});
            PremulPixel* acc_ptr = row_acc.data();

            for (int i = -kernel_radius; i <= kernel_radius; ++i) {
                const int32_t cy = std::clamp(y + i, 0, height - 1);
                const PremulPixel* temp_row = temp.data() + static_cast<size_t>(cy) * width;
                const float w = kernel_ptr[i + kernel_radius];

                for (int32_t x = 0; x < width; ++x) {
                    acc_ptr[x].pr += temp_row[x].pr * w;
                    acc_ptr[x].pg += temp_row[x].pg * w;
                    acc_ptr[x].pb += temp_row[x].pb * w;
                    acc_ptr[x].a += temp_row[x].a * w;
                }
            }

            for (int32_t x = 0; x < width; ++x) {
                const float sum_a = acc_ptr[x].a;
                if (sum_a >= 0.5f) {
                    const float inv_a = 1.0f / sum_a;
                    const uint8_t r = static_cast<uint8_t>(std::clamp(std::round(acc_ptr[x].pr * inv_a), 0.0f, 255.0f));
                    const uint8_t g = static_cast<uint8_t>(std::clamp(std::round(acc_ptr[x].pg * inv_a), 0.0f, 255.0f));
                    const uint8_t b = static_cast<uint8_t>(std::clamp(std::round(acc_ptr[x].pb * inv_a), 0.0f, 255.0f));
                    const uint8_t a = static_cast<uint8_t>(std::clamp(std::round(sum_a), 0.0f, 255.0f));
                    dst_row[x] = Color32(r, g, b, a);
                } else {
                    dst_row[x] = Color32::Transparent();
                }
            }
        }
    }
}

} // namespace

void FilterMath::BuildBrightnessContrastLut(int brightness,
                                            int contrast,
                                            std::array<uint8_t, 256>& out_lut) noexcept {
    const float b = static_cast<float>(std::clamp(brightness, -100, 100)) * 2.55f;
    const float c = static_cast<float>(std::clamp(contrast, -100, 100));

    float factor = 1.0f;
    if (c >= 0.0f) {
        // Mapeia [0, 100] para ganho progressivo de contraste
        const float c_scaled = c * 2.55f;
        factor = (259.0f * (c_scaled + 255.0f)) / (255.0f * (259.0f - c_scaled));
    } else {
        // Mapeia [-100, 0] para redução suave até cinza plano em -100
        factor = (c + 100.0f) / 100.0f;
    }

    for (int i = 0; i < 256; ++i) {
        const float val = factor * (static_cast<float>(i) - 128.0f) + 128.0f + b;
        out_lut[static_cast<size_t>(i)] = static_cast<uint8_t>(std::clamp(std::round(val), 0.0f, 255.0f));
    }
}

void FilterMath::RgbToHsv(Color32 in, float& h, float& s, float& v) noexcept {
    const float r = static_cast<float>(in.r) / 255.0f;
    const float g = static_cast<float>(in.g) / 255.0f;
    const float b = static_cast<float>(in.b) / 255.0f;

    const float max_c = std::max({r, g, b});
    const float min_c = std::min({r, g, b});
    const float delta = max_c - min_c;

    v = max_c;
    s = (max_c > 1e-6f) ? (delta / max_c) : 0.0f;

    if (delta < 1e-6f) {
        h = 0.0f;
    } else if (max_c == r) {
        h = 60.0f * std::fmod((g - b) / delta, 6.0f);
    } else if (max_c == g) {
        h = 60.0f * (((b - r) / delta) + 2.0f);
    } else {
        h = 60.0f * (((r - g) / delta) + 4.0f);
    }

    if (h < 0.0f) {
        h += 360.0f;
    }
}

Color32 FilterMath::HsvToRgb(float h, float s, float v, uint8_t a) noexcept {
    h = std::fmod(h, 360.0f);
    if (h < 0.0f) {
        h += 360.0f;
    }
    s = std::clamp(s, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);

    const float c = v * s;
    const float h_sector = h / 60.0f;
    const float x = c * (1.0f - std::abs(std::fmod(h_sector, 2.0f) - 1.0f));
    const float m = v - c;

    static constexpr int kSectorChannels[6][3] = {
        {1, 2, 0},
        {2, 1, 0},
        {0, 1, 2},
        {0, 2, 1},
        {2, 0, 1},
        {1, 0, 2}
    };

    const float components[3] = {0.0f, c, x};
    const int sector = std::clamp(static_cast<int>(std::floor(h_sector)), 0, 5);
    const float r_prime = components[kSectorChannels[sector][0]];
    const float g_prime = components[kSectorChannels[sector][1]];
    const float b_prime = components[kSectorChannels[sector][2]];

    const uint8_t r = static_cast<uint8_t>(std::clamp(std::round((r_prime + m) * 255.0f), 0.0f, 255.0f));
    const uint8_t g = static_cast<uint8_t>(std::clamp(std::round((g_prime + m) * 255.0f), 0.0f, 255.0f));
    const uint8_t b = static_cast<uint8_t>(std::clamp(std::round((b_prime + m) * 255.0f), 0.0f, 255.0f));

    return Color32(r, g, b, a);
}

Color32 FilterMath::ApplyHsvAdjustment(Color32 in,
                                         int hue_deg,
                                         int sat_percent,
                                         int val_percent) noexcept {
    if (in.a == 0) {
        return Color32::Transparent();
    }
    if (hue_deg == 0 && sat_percent == 0 && val_percent == 0) {
        return in;
    }

    float h = 0.0f;
    float s = 0.0f;
    float v = 0.0f;
    RgbToHsv(in, h, s, v);

    h += static_cast<float>(hue_deg);

    if (sat_percent >= 0) {
        s += (1.0f - s) * (static_cast<float>(sat_percent) / 100.0f);
    } else {
        s *= (1.0f + static_cast<float>(sat_percent) / 100.0f);
    }

    if (val_percent >= 0) {
        v += (1.0f - v) * (static_cast<float>(val_percent) / 100.0f);
    } else {
        v *= (1.0f + static_cast<float>(val_percent) / 100.0f);
    }

    return HsvToRgb(h, s, v, in.a);
}

void FilterMath::ComputeGaussianKernel(float radius, std::vector<float>& out_weights) noexcept {
    const float safe_radius = std::max(0.1f, radius);
    const float sigma = safe_radius * 0.5f;
    const int k = std::max(1, static_cast<int>(std::ceil(2.5f * sigma)));
    const int size = 2 * k + 1;

    out_weights.resize(static_cast<size_t>(size));
    const float two_sigma_sq = 2.0f * sigma * sigma;

    float sum = 0.0f;
    for (int i = -k; i <= k; ++i) {
        const float w = std::exp(-static_cast<float>(i * i) / two_sigma_sq);
        out_weights[static_cast<size_t>(i + k)] = w;
        sum += w;
    }

    if (sum > 1e-6f) {
        for (float& w : out_weights) {
            w /= sum;
        }
    }
}

void FilterMath::SeparableGaussianBlur(const Color32* src,
                                       Color32* dst,
                                       int32_t width,
                                       int32_t height,
                                       float radius) {
    if (!src || !dst || width <= 0 || height <= 0) {
        return;
    }

    if (radius <= 0.1f) {
        std::copy_n(src, static_cast<size_t>(width) * height, dst);
        return;
    }

    std::vector<float> kernel;
    ComputeGaussianKernel(radius, kernel);
    const int k = static_cast<int>(kernel.size() / 2);
    const int k_size = static_cast<int>(kernel.size());

    std::vector<PremulPixel> temp(static_cast<size_t>(width) * height);
    RunHorizontalBlurPass(src, temp, width, height, kernel.data(), k, k_size);
    RunVerticalBlurPass(temp, dst, width, height, kernel.data(), k);
}

} // namespace Draw
