#include "gpu_stack_tiles.hpp"

#if QT_CONFIG(opengl)

#include "gpu_stack_shader.hpp"
#include "gpu_stroke_shaders.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"

#include <string>

namespace Draw {

bool GpuStackTiles::Begin(Gpu::Context& context, const Canvas& canvas, const LayerSandwich& sandwich) {
    context_ = &context;
    tiles_.clear();
    if (!program_tried_) {
        program_tried_ = true;
        program_ = context.BuildProgram(GpuDab::kTileVertexShader, GpuDab::StackFragment());
        if (program_ != 0) {
            uniforms_ = Gpu::Uniforms(context.Gl(), program_);
            has_below_at_ = uniforms_.At("has_below");
            has_clip_base_at_ = uniforms_.At("has_clip_base");
            for (size_t i = 0; i < kMaxSandwichSteps; ++i) {
                has_step_at_[i] = uniforms_.At(("has_step" + std::to_string(i)).c_str());
            }
        }
    }
    below_filter_ = sandwich.has_below ? SandwichBelowFilter(canvas, sandwich) : LayerFilter{};
    step_filters_.clear();
    for (const SandwichStep& step : sandwich.above) {
        step_filters_.push_back(SandwichStepFilter(step));
    }
    return program_ != 0;
}

void GpuStackTiles::Use(const Canvas& canvas, const LayerSandwich& sandwich) {
    QOpenGLExtraFunctions* gl = context_->Gl();
    const Layer& layer = *canvas.GetLayer(sandwich.layer_index);
    const Color32 main_color = layer.LayerColor();
    const Color32 sub_color = layer.SubColor();
    gl->glUseProgram(program_);
    gl->glUniform1i(uniforms_.At("layer"), GpuDab::kStackLayerUnit);
    gl->glUniform1i(uniforms_.At("below"), GpuDab::kStackBelowUnit);
    gl->glUniform1i(uniforms_.At("cover"), GpuDab::kStackCoverUnit);
    gl->glUniform1i(uniforms_.At("has_cover"), sandwich.layer_covered ? 1 : 0);
    gl->glUniform1i(uniforms_.At("clip_base"), GpuDab::kStackClipBaseUnit);
    gl->glUniform1i(uniforms_.At("in_clip_group"), sandwich.in_clip_group ? 1 : 0);
    gl->glUniform1i(uniforms_.At("layer_mode"), static_cast<int>(sandwich.layer_mode));
    gl->glUniform1i(uniforms_.At("has_layer_color"), layer.HasLayerColor() ? 1 : 0);
    gl->glUniform3f(uniforms_.At("layer_color"), main_color.r, main_color.g, main_color.b);
    gl->glUniform3f(uniforms_.At("sub_color"), sub_color.r, sub_color.g, sub_color.b);
    for (size_t i = 0; i < kMaxSandwichSteps; ++i) {
        const std::string n = std::to_string(i);
        const bool used = i < sandwich.above.size();
        gl->glUniform1i(uniforms_.At(("step" + n).c_str()), GpuDab::kStackFirstStepUnit + static_cast<int>(i));
        gl->glUniform1i(uniforms_.At(("step_mode" + n).c_str()), used ? static_cast<int>(sandwich.above[i].mode) : 0);
        gl->glUniform1i(uniforms_.At(("step_clipped" + n).c_str()), used && sandwich.above[i].clipped_to_layer ? 1 : 0);
    }
}

GLuint GpuStackTiles::Upload(bool has_content) {
    return has_content ? context_->MakeTexture(GL_RGBA8, Tile::SIZE, Tile::SIZE, GL_RGBA, GL_UNSIGNED_BYTE,
                                               scratch_pixels_.data(), false)
                       : 0;
}

GpuStackTiles::Parts& GpuStackTiles::PartsOf(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx,
                                             int32_t ty) {
    const auto [slot, is_new] = tiles_.try_emplace(MakeTileKey(tx, ty));
    Parts& parts = slot->second;
    if (!is_new) {
        return parts;
    }
    QOpenGLExtraFunctions* gl = context_->Gl();
    scratch_pixels_.resize(Tile::PIXEL_COUNT);
    if (sandwich.has_below) {
        parts.below.Reset(gl, Upload(Renderer::ComposeTileStraight(canvas, tx, ty, below_filter_, scratch_refs_,
                                                                   scratch_pixels_.data())));
    }
    if (sandwich.in_clip_group) {
        parts.clip_base.Reset(gl, Upload(ComposeSandwichClipBase(canvas, sandwich, tx, ty, scratch_refs_,
                                                                 scratch_pixels_.data())));
    }
    if (sandwich.layer_covered) {
        scratch_cover_.resize(Tile::PIXEL_COUNT);
        ComposeSandwichCover(canvas, sandwich, tx, ty, scratch_cover_.data());
        parts.cover.Reset(gl, context_->MakeTexture(GL_R8, Tile::SIZE, Tile::SIZE, GL_RED, GL_UNSIGNED_BYTE,
                                                    scratch_cover_.data(), false));
    }
    for (size_t i = 0; i < sandwich.above.size(); ++i) {
        parts.steps[i].Reset(gl, Upload(ComposeSandwichStep(canvas, sandwich.above[i], step_filters_[i], tx, ty,
                                                            scratch_refs_, scratch_pixels_.data())));
    }
    return parts;
}

void GpuStackTiles::BindOne(int unit, const Gpu::Texture& texture) {
    context_->Gl()->glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    context_->Gl()->glBindTexture(GL_TEXTURE_2D, texture.Id());
}

void GpuStackTiles::Bind(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty) {
    QOpenGLExtraFunctions* gl = context_->Gl();
    const Parts& parts = PartsOf(canvas, sandwich, tx, ty);
    BindOne(GpuDab::kStackBelowUnit, parts.below);
    gl->glUniform1i(has_below_at_, parts.below ? 1 : 0);
    BindOne(GpuDab::kStackCoverUnit, parts.cover);
    BindOne(GpuDab::kStackClipBaseUnit, parts.clip_base);
    gl->glUniform1i(has_clip_base_at_, parts.clip_base ? 1 : 0);
    for (size_t i = 0; i < kMaxSandwichSteps; ++i) {
        BindOne(GpuDab::kStackFirstStepUnit + static_cast<int>(i), parts.steps[i]);
        gl->glUniform1i(has_step_at_[i], parts.steps[i] ? 1 : 0);
    }
}

uint64_t GpuStackTiles::WorstCaseBytes(const Canvas& canvas, const LayerSandwich& sandwich) noexcept {
    const uint64_t cols = static_cast<uint64_t>((canvas.Width() + Tile::SIZE - 1) / Tile::SIZE);
    const uint64_t rows = static_cast<uint64_t>((canvas.Height() + Tile::SIZE - 1) / Tile::SIZE);
    const uint64_t images = sandwich.above.size() + (sandwich.has_below ? 1 : 0) + (sandwich.in_clip_group ? 1 : 0);
    return cols * rows * (images * Tile::BYTE_SIZE + (sandwich.layer_covered ? Tile::PIXEL_COUNT : 0));
}

uint64_t GpuStackTiles::TextureBytes() const noexcept {
    uint64_t bytes = 0;
    for (const auto& [key, parts] : tiles_) {
        bytes += parts.below ? Tile::BYTE_SIZE : 0;
        bytes += parts.clip_base ? Tile::BYTE_SIZE : 0;
        bytes += parts.cover ? Tile::PIXEL_COUNT : 0;
        for (const Gpu::Texture& step : parts.steps) {
            bytes += step ? Tile::BYTE_SIZE : 0;
        }
    }
    return bytes;
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
