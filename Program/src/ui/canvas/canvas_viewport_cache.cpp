#include "canvas_viewport_cache.hpp"
#include "canvas_gpu_view.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// O estado registrado é comparado por igualdade estrita, exceto zoom/rotação,
// que vêm de acumulação em ponto flutuante e não precisam ser recompostos por
// um bit de diferença: 1e-6 é ordens de grandeza abaixo de qualquer mudança
// visível (o menor passo de zoom do app é 0,8x).
constexpr double kViewEpsilon = 1e-6;

bool SameView(const ViewState& a, const ViewState& b) noexcept {
    return a.pan.x == b.pan.x && a.pan.y == b.pan.y &&
           std::abs(a.zoom - b.zoom) <= kViewEpsilon &&
           std::abs(a.rotation_rad - b.rotation_rad) <= kViewEpsilon &&
           a.flip_horizontal == b.flip_horizontal &&
           a.grayscale_view == b.grayscale_view &&
           a.tones_view == b.tones_view;
}

} // namespace

bool CanvasViewportCache::EnsureImage(QSize logical_size, double dpr) {
    if (logical_size.isEmpty()) {
        image_ = QImage();
        has_content_ = false;
        return false;
    }
    const int w = std::max(1, static_cast<int>(std::lround(logical_size.width() * dpr)));
    const int h = std::max(1, static_cast<int>(std::lround(logical_size.height() * dpr)));
    // O DPR também entra na comparação: para uma viewport minúscula o tamanho
    // físico arredondado pode coincidir com outro DPR, e o blit usa o DPR
    // gravado na imagem.
    if (!image_.isNull() && image_.width() == w && image_.height() == h &&
        dpr_ == dpr) {
        return false;
    }
    image_ = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    // O DPR precisa acompanhar a imagem para que o blit 1:1 use coordenadas
    // lógicas e não redimensione nada.
    image_.setDevicePixelRatio(dpr);
    dpr_ = dpr;
    has_content_ = false;
    return true;
}

bool CanvasViewportCache::Matches(const ViewState& view, QSize logical_size,
                                  int32_t canvas_width, int32_t canvas_height,
                                  Color32 paper_color) const noexcept {
    return has_content_ &&
           logical_size == logical_size_ &&
           canvas_width == canvas_width_ &&
           canvas_height == canvas_height_ &&
           SameView(view, view_) &&
           paper_color == paper_color_;
}

void CanvasViewportCache::MarkBuilt(const ViewState& view, QSize logical_size,
                                    int32_t canvas_width, int32_t canvas_height,
                                    Color32 paper_color) noexcept {
    view_ = view;
    logical_size_ = logical_size;
    canvas_width_ = canvas_width;
    canvas_height_ = canvas_height;
    paper_color_ = paper_color;
    has_content_ = !image_.isNull();
}

void CanvasViewportCache::MarkBuiltElsewhere(const ViewState& view, QSize logical_size, int32_t canvas_width,
                                             int32_t canvas_height, Color32 paper_color) noexcept {
    MarkBuilt(view, logical_size, canvas_width, canvas_height, paper_color);
    image_ = QImage();   // EnsureImage a recria (e descarta este registro) se o processador voltar a pintar
    has_content_ = true;
}

void CanvasViewportCache::Build(const std::unordered_map<uint64_t, QImage>& tile_cache, const Canvas& canvas,
                                const ViewState& view, QSize logical_size) {
    CanvasGpuView::BuildViewportImage(image_, tile_cache, canvas, view, logical_size);
}

} // namespace Draw
