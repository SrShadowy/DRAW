#pragma once

#include "../base/types.hpp"
#include "../layers/layer.hpp"
#include "../selection/selection.hpp"
#include "../effects/wet_paint.hpp"
#include <vector>
#include <memory>
#include <unordered_map>
#include <utility>

namespace Draw {

// Âncora do conteúdo ao mudar o tamanho do canvas (F44). TopLeft mantém as coordenadas; Center
// desloca o desenho para o centro continuar no centro.
enum class CanvasAnchor : uint8_t {
    TopLeft = 0,
    Center
};

// Quanto o desenho anda (x, y) quando a folha muda de tamanho com esta âncora.
[[nodiscard]] constexpr std::pair<int32_t, int32_t> CanvasResizeShift(int32_t old_width, int32_t old_height,
                                                                      int32_t new_width, int32_t new_height,
                                                                      CanvasAnchor anchor) noexcept {
    if (anchor != CanvasAnchor::Center) {
        return {0, 0};
    }
    return {(new_width - old_width) / 2, (new_height - old_height) / 2};
}

// Giro ou espelho do documento inteiro (F51). Não é a vista: os pixels mudam de lugar.
enum class CanvasOrientation : uint8_t {
    RotateCw = 0,    // 90° horário (largura e altura trocam)
    RotateCcw,       // 90° anti-horário (largura e altura trocam)
    Rotate180,
    FlipHorizontal,  // espelha da esquerda para a direita
    FlipVertical     // espelha de cima para baixo
};

// O giro de 90° (para qualquer lado) troca largura e altura.
[[nodiscard]] constexpr bool SwapsDimensions(CanvasOrientation op) noexcept {
    return op == CanvasOrientation::RotateCw || op == CanvasOrientation::RotateCcw;
}

// A operação que desfaz `op` (giro horário ↔ anti-horário; os outros desfazem a si mesmos).
[[nodiscard]] constexpr CanvasOrientation InverseOrientation(CanvasOrientation op) noexcept {
    if (op == CanvasOrientation::RotateCw) {
        return CanvasOrientation::RotateCcw;
    }
    if (op == CanvasOrientation::RotateCcw) {
        return CanvasOrientation::RotateCw;
    }
    return op;
}

inline constexpr int32_t kMinCanvasDimensionPx = 1;
inline constexpr int32_t kMaxCanvasDimensionPx = 100000;
inline constexpr int32_t kMinCanvasDpi = 1;
inline constexpr int32_t kMaxCanvasDpi = 100000;

// Orquestrador do Canvas do Documento
class Canvas {
public:
    Canvas(int32_t width = 1920, int32_t height = 1080, double dpi = 300.0);
    ~Canvas() = default;

    // Dimensões do Canvas
    [[nodiscard]] int32_t Width() const noexcept { return width_; }
    [[nodiscard]] int32_t Height() const noexcept { return height_; }
    [[nodiscard]] double DPI() const noexcept { return dpi_; }
    // DPI é metadado físico: não reamostra pixel. Valor não finito ou <= 0 é ignorado.
    void SetDPI(double dpi) noexcept;

    [[nodiscard]] bool IsModified() const noexcept { return is_modified_; }
    void SetModified(bool m) noexcept {
        is_modified_ = m;
        if (m) {
            ++modification_count_;
        }
    }
    // Quantas vezes o documento foi marcado como modificado: distingue "continua sujo" de "mudou de
    // novo" (o autosave não regrava um documento que não mudou desde o último snapshot).
    [[nodiscard]] uint64_t ModificationCount() const noexcept { return modification_count_; }

    // F21h (ADR 002): relógio de secagem da tinta molhada, +1 por traço de pincel (BrushEngine::
    // EndStroke). Nunca recua (nem no desfazer); vai no arquivo e, no coop, vem do Host.
    [[nodiscard]] uint32_t WetClock() const noexcept { return wet_clock_; }
    void AdvanceWetClock() noexcept {
        if (wet_clock_ < kWetClockMax) {
            ++wet_clock_;
        }
    }
    void SetWetClock(uint32_t clock) noexcept { wet_clock_ = std::min(clock, kWetClockMax); }

    [[nodiscard]] Color32 PaperColor() const noexcept { return paper_color_; }
    void SetPaperColor(Color32 color) noexcept { paper_color_ = color; }

    // Troca SÓ as dimensões (replay e undo de recorte/redimensionamento). A UI usa ResizeCanvas.
    void Resize(int32_t new_width, int32_t new_height) noexcept;
    // F44: muda o tamanho do canvas preservando o conteúdo. Sem reamostragem: crescer revela área
    // nova; diminuir descarta o que fica fora. Reamostra grid, máscara, umidade e Linework.
    Status ResizeCanvas(int32_t new_width, int32_t new_height, CanvasAnchor anchor) noexcept;
    Status Crop(const RectI& crop_rect) noexcept;
    // F51: gira ou espelha a folha inteira: grid, máscara, umidade, Linework e seleção juntos, sem
    // reamostrar (cada pixel vai para um lugar exato). Pixel fora da folha é descartado.
    Status Reorient(CanvasOrientation op) noexcept;

    // Gerenciamento da Pilha de Camadas (Layer Stack)
    LayerPtr AddLayer(const std::string& name = "", LayerType type = LayerType::Raster);
    LayerPtr AddFolder(const std::string& name = "");
    Status InsertLayer(size_t index, LayerPtr layer) noexcept;
    void ReplaceLayer(size_t index, LayerPtr layer) noexcept;
    Status MergeLayerDown(size_t index) noexcept;
    Status RemoveLayer(size_t index) noexcept;
    void ClearLayers() noexcept;
    Status MoveLayer(size_t from_index, size_t to_index) noexcept;
    // Permuta as camadas para a ordem dada (ids, de baixo para cima). So reordena: nao leva filhas
    // junto com a pasta (MoveLayer leva) nem muda pasta-mae. A ativa continua a mesma camada.
    // InvalidParam se `ids` nao for exatamente o conjunto atual.
    Status SetLayerOrder(const std::vector<int>& ids) noexcept;
    
    [[nodiscard]] size_t LayerCount() const noexcept { return layers_.size(); }
    [[nodiscard]] int NextLayerId() noexcept { return next_layer_id_++; }
    [[nodiscard]] Layer* GetLayer(size_t index) noexcept;
    [[nodiscard]] const Layer* GetLayer(size_t index) const noexcept;
    [[nodiscard]] LayerPtr GetLayerPtr(size_t index) const noexcept;
    [[nodiscard]] Layer* FindLayerById(int id) noexcept;
    [[nodiscard]] const Layer* FindLayerById(int id) const noexcept;
    [[nodiscard]] int FindLayerIndexById(int id) const noexcept;
    void EnsureNextLayerIdGreaterThan(int id) noexcept {
        if (id >= next_layer_id_) {
            next_layer_id_ = id + 1;
        }
    }

    [[nodiscard]] size_t ActiveLayerIndex() const noexcept { return active_layer_index_; }
    void SetActiveLayerIndex(size_t index) noexcept;
    [[nodiscard]] Layer* ActiveLayer() noexcept;
    [[nodiscard]] const Layer* ActiveLayer() const noexcept;

    // Seleção Ativa do Canvas
    [[nodiscard]] Selection& GetSelection() noexcept { return selection_; }
    [[nodiscard]] const Selection& GetSelection() const noexcept { return selection_; }

    void RebuildIdIndexMap() noexcept;

    // Métricas de Consumo
    [[nodiscard]] size_t TotalMemoryBytes() const noexcept;

    // Amostragem de cor composta (com fundo de papel e mesclagem de camadas)
    [[nodiscard]] Color32 SampleCompositedPixel(int32_t x, int32_t y) const noexcept;

private:
    // A cor do ponto só com o que pertence a `scope` (pasta composta à parte; nullptr = documento),
    // por cima de `result`.
    [[nodiscard]] Color32 SampleScopePixel(const Layer* scope, int32_t x, int32_t y, Color32 result) const noexcept;

    int32_t width_ = 1920;
    int32_t height_ = 1080;
    double dpi_ = 300.0;
    Color32 paper_color_{255, 255, 255, 255};
    int next_layer_id_ = 1;

    std::vector<LayerPtr> layers_;
    std::unordered_map<int, size_t> id_to_index_;
    size_t active_layer_index_ = 0;
    Selection selection_;

    bool is_modified_ = false;
    uint64_t modification_count_ = 0;
    uint32_t wet_clock_ = 0;
};


using CanvasPtr = std::shared_ptr<Canvas>;

} // namespace Draw
