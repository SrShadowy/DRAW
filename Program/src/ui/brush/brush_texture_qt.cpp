#include "brush_texture_qt.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_texture_generators.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Draw {
namespace {

constexpr int kGrayRedWeight = 11;     // mesmos pesos do Krita (e do BrushTip::FromRgba8)
constexpr int kGrayGreenWeight = 16;
constexpr int kGrayBlueWeight = 5;
constexpr int kGrayWeightSum = 32;
constexpr int kMinPatternSide = 2;
constexpr int kCutoffMaskOut = 1;
constexpr int kCutoffMaskIn = 2;
constexpr double kByteMax = 255;
constexpr double kZero = 0;
constexpr double kUnit = 1;
constexpr double kMid = kUnit / 2;

double PixelValue(QRgb px, const PatternAdjust& adjust) {
    const int gray = (qRed(px) * kGrayRedWeight + qGreen(px) * kGrayGreenWeight + qBlue(px) * kGrayBlueWeight) /
                     kGrayWeightSum;
    const double alpha = qAlpha(px) / kByteMax;
    double v = gray / kByteMax * alpha + (kUnit - alpha);   // transparente conta como branco
    v -= adjust.brightness;
    v = std::clamp((v - kMid) * adjust.contrast + kMid, kZero, kUnit);
    if (adjust.invert) {
        v = kUnit - v;
    }
    const bool outside = v < adjust.cutoff_left / kByteMax || v > adjust.cutoff_right / kByteMax;
    if (outside && adjust.cutoff_policy == kCutoffMaskOut) {
        return kZero;
    }
    if (outside && adjust.cutoff_policy == kCutoffMaskIn) {
        return kUnit;
    }
    return v;
}

} // namespace

QImage PatternToTextureImage(const QImage& pattern, const PatternAdjust& adjust) {
    if (pattern.isNull()) {
        return {};
    }
    QImage source = pattern.convertToFormat(QImage::Format_ARGB32);
    if (adjust.scale > 0 && std::fabs(adjust.scale - kUnit) > std::numeric_limits<double>::epsilon()) {
        const int w = std::max(kMinPatternSide, static_cast<int>(std::lround(source.width() * adjust.scale)));
        const int h = std::max(kMinPatternSide, static_cast<int>(std::lround(source.height() * adjust.scale)));
        source = source.scaled(w, h, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (source.width() > kMaxTextureDimension || source.height() > kMaxTextureDimension) {
        source = source.scaled(kMaxTextureDimension, kMaxTextureDimension, Qt::KeepAspectRatio,
                               Qt::SmoothTransformation);
    }
    QImage out(source.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < source.height(); ++y) {
        const auto* src = reinterpret_cast<const QRgb*>(source.constScanLine(y));
        uchar* dst = out.scanLine(y);
        for (int x = 0; x < source.width(); ++x) {
            dst[x] = static_cast<uchar>(std::lround(kByteMax - PixelValue(src[x], adjust) * kByteMax));
        }
    }
    return out;
}

std::shared_ptr<BrushTip> TextureFromFile(const QString& png_path) {
    return BrushTipFromImageFile(png_path.toStdString(), kMaxTextureDimension);
}

PatternAdjust AdjustFromRecipe(const TextureRecipe& recipe) {
    PatternAdjust adjust;
    adjust.scale = recipe.scale;
    adjust.brightness = recipe.brightness;
    adjust.contrast = recipe.contrast;
    adjust.invert = recipe.invert;
    adjust.cutoff_policy = recipe.cutoff_policy;
    adjust.cutoff_left = recipe.cutoff_left;
    adjust.cutoff_right = recipe.cutoff_right;
    return adjust;
}

std::shared_ptr<BrushTip> TextureFromRecipe(const TextureRecipe& recipe) {
    QImage pattern;
    if (recipe.source == TextureSource::Image) {
        pattern = QImage(QString::fromStdString(recipe.image_path));
    } else if (recipe.source != TextureSource::Baked) {
        const std::vector<uint8_t> bytes =
            GenerateProceduralTexture(recipe.source, recipe.size, recipe.detail, recipe.seed);
        if (!bytes.empty()) {
            pattern = QImage(recipe.size, recipe.size, QImage::Format_Grayscale8);
            for (int y = 0; y < recipe.size; ++y) {
                std::copy_n(bytes.data() + static_cast<size_t>(y) * recipe.size, recipe.size, pattern.scanLine(y));
            }
        }
    }
    if (pattern.isNull()) {
        return nullptr;
    }
    return BrushTipFromQImage(PatternToTextureImage(pattern, AdjustFromRecipe(recipe)), "", kMaxTextureDimension);
}

} // namespace Draw
