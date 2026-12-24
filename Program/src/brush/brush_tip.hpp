#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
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
    [[nodiscard]] size_t MemoryBytes() const noexcept {
        return static_cast<size_t>(width_) * static_cast<size_t>(height_);
    }
    // Uma ponta adiada (FromDeferred) abre a máscara aqui, na primeira vez, de qualquer thread.
    [[nodiscard]] const std::vector<uint8_t>& Mask() const noexcept {
        if (deferred_.load(std::memory_order_acquire)) {
            OpenDeferred();
        }
        return mask_;
    }
    // A máscara ainda não foi aberta?
    [[nodiscard]] bool IsDeferred() const noexcept { return deferred_.load(std::memory_order_acquire); }
    // Identifica o conteúdo sem abrir a máscara (0 = não veio adiada: só a máscara diz).
    [[nodiscard]] uint64_t ContentKey() const noexcept { return content_key_; }
    // A máscara adiada não pôde ser aberta (dados estragados): ficou vazia e não pode ser gravada
    // por cima do original.
    [[nodiscard]] bool FailedToOpen() const noexcept { return failed_.load(std::memory_order_acquire); }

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

    // Ponta que só abre a máscara quando alguém a usa (a biblioteca de pincéis no disco): `open`
    // devolve largura × altura bytes, ou vazio se não conseguiu. É chamado uma vez e solto depois.
    using OpenMaskFn = std::function<std::vector<uint8_t>()>;
    static std::shared_ptr<BrushTip> FromDeferred(
        int width,
        int height,
        uint64_t content_key,
        OpenMaskFn open);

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
    // 1 byte por pixel (0 = transparente, 255 = 100% tinta). Só muda ao abrir a ponta adiada.
    mutable std::vector<uint8_t> mask_;
    uint64_t content_key_ = 0;
    mutable std::atomic<bool> deferred_{false};
    mutable std::atomic<bool> failed_{false};
    mutable std::mutex open_mutex_;
    mutable OpenMaskFn open_;

    void OpenDeferred() const noexcept;
};

using BrushTipPtr = std::shared_ptr<BrushTip>;

} // namespace Draw
