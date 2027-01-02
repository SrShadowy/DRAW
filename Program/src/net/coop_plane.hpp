#pragma once

// F25 na sala: a máscara é um segundo PLANO da camada. Nas mensagens e nas tabelas de ladrilhos
// (versões, desfazer, prévias, conferência) o campo da camada guarda o endereço do plano: o próprio
// id para os pixels, o id com `kMaskPlaneFlag` para a máscara. Assim a máscara segue as mesmas
// regras dos pixels, e escrever numa não conflita com escrever na outra. C++ puro, sem Qt.

#include "../core/canvas/canvas.hpp"
#include "../core/layers/layer.hpp"

#include <cstdint>
#include <utility>

namespace Draw::Coop {

inline constexpr int32_t kMaskPlaneFlag = 1 << 30;   // id de camada nunca chega aqui

[[nodiscard]] constexpr bool IsMaskPlane(int32_t plane) noexcept {
    return plane > 0 && (plane & kMaskPlaneFlag) != 0;
}
[[nodiscard]] constexpr int32_t MaskPlaneOf(int32_t layer_id) noexcept {
    return layer_id | kMaskPlaneFlag;
}
[[nodiscard]] constexpr int32_t LayerOfPlane(int32_t plane) noexcept {
    return IsMaskPlane(plane) ? (plane & ~kMaskPlaneFlag) : plane;
}

[[nodiscard]] inline Layer* FindPlaneLayer(Canvas& canvas, int32_t plane) {
    return canvas.FindLayerById(LayerOfPlane(plane));
}
[[nodiscard]] inline const Layer* FindPlaneLayer(const Canvas& canvas, int32_t plane) {
    return canvas.FindLayerById(LayerOfPlane(plane));
}
// O plano existe para pintar: os pixels de uma camada raster, ou a máscara de qualquer camada.
[[nodiscard]] inline bool HoldsTiles(const Layer& layer, int32_t plane) noexcept {
    return IsMaskPlane(plane) || layer.Type() == LayerType::Raster;
}
[[nodiscard]] inline SparseGrid& PlaneGrid(Layer& layer, int32_t plane) noexcept {
    return IsMaskPlane(plane) ? layer.MaskGrid() : layer.Grid();
}
[[nodiscard]] inline const SparseGrid& PlaneGrid(const Layer& layer, int32_t plane) noexcept {
    return IsMaskPlane(plane) ? layer.MaskGrid() : layer.Grid();
}

// Quantos ladrilhos cobrem um lado de `px` pixels, e a folha inteira (colunas, linhas).
[[nodiscard]] constexpr int32_t TilesAlong(int32_t px) noexcept {
    return (px + Tile::SIZE - 1) / Tile::SIZE;
}
[[nodiscard]] inline std::pair<int32_t, int32_t> SheetTiles(const Canvas& canvas) noexcept {
    return {TilesAlong(canvas.Width()), TilesAlong(canvas.Height())};
}

// O que a camada tem de máscara. Unchanged = a edição não mexe nisso (só nos ladrilhos).
enum class MaskState : uint8_t { Unchanged = 0, None = 1, On = 2, Off = 3 };
inline constexpr uint8_t kMaxMaskState = static_cast<uint8_t>(MaskState::Off);

// Criar, excluir, aplicar, ativar ou desativar. `before` serve ao desfazer e à conferência do Host.
struct MaskChange {
    MaskState before = MaskState::Unchanged;
    MaskState after = MaskState::Unchanged;
    [[nodiscard]] bool Any() const noexcept { return after != MaskState::Unchanged; }
    [[nodiscard]] MaskChange Reversed() const noexcept { return {after, before}; }
};

[[nodiscard]] inline MaskState MaskStateOf(const Layer& layer) noexcept {
    if (!layer.HasMask()) {
        return MaskState::None;
    }
    return layer.IsMaskActive() ? MaskState::On : MaskState::Off;
}

// Máscara que nasce começa sem ladrilho nenhum (os dela vêm no mesmo commit, DEPOIS disto); a que
// sai leva os que tinha.
inline void ApplyMaskState(Layer& layer, MaskState state) {
    if (state == MaskState::Unchanged || state == MaskStateOf(layer)) {
        return;
    }
    const bool wanted = state != MaskState::None;
    if (wanted != layer.HasMask()) {
        layer.MaskGrid().Clear();
        layer.EnableMask(wanted);
    }
    if (wanted) {
        layer.SetMaskActive(state == MaskState::On);
    } else {
        layer.SetMaskPaintTarget(false);
    }
    layer.BumpRevision();
}

} // namespace Draw::Coop
