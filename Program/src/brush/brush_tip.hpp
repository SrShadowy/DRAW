#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Draw {

inline constexpr int kDefaultMaxTipDimension = 512;

// Ponta de pincel rasterizada de alta performance e baixo consumo de memória (8-bit alpha)
class BrushTip {
public:
    using ImageFileLoaderFn = std::shared_ptr<BrushTip>(*)(const std::string& file_path, int max_dimension);

    BrushTip(int width, int height, std::string name = "");
    ~BrushTip() = default;

    [[nodiscard]] int Width() const noexcept { return width_; }
    [[nodiscard]] int Height() const noexcept { return height_; }
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }
    [[nodiscard]] size_t MemoryBytes() const noexcept { return mask_.size(); }
    [[nodiscard]] const std::vector<uint8_t>& Mask() const noexcept { return mask_; }

    // Amostragem bilinear normalizada (u, v variam de -1.0 a +1.0)
    [[nodiscard]] double Sample(double u, double v) const noexcept;

    // Registro opcional de carregador de arquivo de imagem (injetado pela camada UI/Qt)
    static void SetImageFileLoader(ImageFileLoaderFn loader) noexcept;

    // Fábricas puras C++20
    static std::shared_ptr<BrushTip> FromMask(
        int width,
        int height,
        std::vector<uint8_t> mask,
        std::string name = "");

    static std::shared_ptr<BrushTip> FromRgba8(
        const uint8_t* rgba,
        int width,
        int height,
        const std::string& name = "",
        int max_dimension = kDefaultMaxTipDimension);

    static std::shared_ptr<BrushTip> FromFile(
        const std::string& file_path,
        int max_dimension = kDefaultMaxTipDimension);

private:
    int width_ = 0;
    int height_ = 0;
    std::string name_;
    std::vector<uint8_t> mask_; // 1 byte por pixel (0 = transparente, 255 = 100% tinta)
};

using BrushTipPtr = std::shared_ptr<BrushTip>;

} // namespace Draw
