#include "gpu_dab_state.hpp"

#if QT_CONFIG(opengl)
#include "gpu_dab_blur_shader.hpp"
#include "gpu_dab_paint_shader.hpp"
#include "gpu_dab_tip_mix_shaders.hpp"
#include "../../brush/brush_tip.hpp"
#include "../../core/tiles/sparse_grid.hpp"
#include <algorithm>
#include <string>

namespace Draw {

bool GpuDabAccelerator::State::EnsurePrograms() {
    if (programs_tried) {
        return absorb_program != 0 && deposit_program != 0;
    }
    programs_tried = true;
    const std::string mix_space = GpuDab::MixSpaceGlsl() + GpuDab::TipMeanGlsl();
    absorb_program = session.GlContext()->BuildProgram(
        GpuDab::kFullVertexShader,
        std::string(GpuDab::kAbsorbFragmentHead) + mix_space + GpuDab::AbsorbFragmentMain());
    deposit_program = session.GlContext()->BuildProgram(
        GpuDab::kBoxVertexShader,
        std::string(GpuDab::kDepositFragmentHead) + mix_space + GpuDab::DepositFragmentMain() + GpuDab::BlurGlsl() +
            GpuDab::PaintGlsl());
    absorb = Gpu::Uniforms(session.Gl(), absorb_program);
    deposit = Gpu::Uniforms(session.Gl(), deposit_program);
    return absorb_program != 0 && deposit_program != 0;
}

void GpuDabAccelerator::State::DropPatch() {
    if (patch_cells == 0) {
        return;
    }
    session.Gl()->glDeleteFramebuffers(2, patch_target);
    session.Gl()->glDeleteTextures(2, patch_lo);
    session.Gl()->glDeleteTextures(2, patch_hi);
    patch_cells = 0;
    DropTipSum();   // os níveis da soma têm o tamanho do patch
}

bool GpuDabAccelerator::State::EnsurePatch(int32_t extent) {
    const SmudgePatchGrid shape = SmudgePatchGrid::ForExtent(extent);
    if (patch_cells == shape.cells && patch_step == shape.step) {
        return true;
    }
    DropPatch();
    patch_step = shape.step;
    for (int i = 0; i < 2; ++i) {
        patch_lo[i] = session.GlContext()->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT, nullptr, true);
        patch_hi[i] = session.GlContext()->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT, nullptr, true);
        patch_target[i] = session.GlContext()->MakeTarget(patch_lo[i], patch_hi[i]);
        if (patch_target[i] == 0) {
            return false;
        }
    }
    patch_cells = shape.cells;
    return true;
}

void GpuDabAccelerator::State::ReportTextureBytes() const {
    const uint64_t patch_bytes = static_cast<uint64_t>(patch_cells) * patch_cells * kPatchBytesPerCell;
    Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp,
                                   session.TextureBytes() + patch_bytes + selection.TextureBytes());
}

GLuint GpuDabAccelerator::State::MaskTexture(const BrushTip& mask) {
    GLuint& texture = masks[&mask];
    if (texture == 0) {
        texture = session.GlContext()->MakeTexture(GL_R8, mask.Width(), mask.Height(), GL_RED, GL_UNSIGNED_BYTE, mask.Mask().data(),
                                   false);
    }
    return texture;
}

void GpuDabAccelerator::State::DropMasks() {
    for (const auto& [mask, texture] : masks) {
        session.Gl()->glDeleteTextures(1, &texture);
    }
    masks.clear();
}

void GpuDabAccelerator::State::SetMixSpace(Gpu::Uniforms& uniforms, ColorMixMode mode) {
    const MixSpaceConstants& space = MixSpace();
    float weights[kMixBands * 3];
    float back[kMixBands * 3];
    for (int band = 0; band < kMixBands; ++band) {
        for (int c = 0; c < 3; ++c) {
            weights[band * 3 + c] = space.band_weights[band][c];
            back[band * 3 + c] = space.bands_to_rgb[c][band];
        }
    }
    session.Gl()->glUniform1i(uniforms.At("mix_mode"), static_cast<int>(mode));
    session.Gl()->glUniform3fv(uniforms.At("band_weights"), kMixBands, weights);
    session.Gl()->glUniform3fv(uniforms.At("bands_to_rgb"), kMixBands, back);
    session.Gl()->glUniform1f(uniforms.At("reflectance_floor"), space.reflectance_floor);
    // As matrizes estão por linhas: GL_TRUE pede a transposição na entrada.
    session.Gl()->glUniformMatrix3fv(uniforms.At("rgb_to_lms"), 1, GL_TRUE, space.rgb_to_lms[0].data());
    session.Gl()->glUniformMatrix3fv(uniforms.At("lms_to_rgb"), 1, GL_TRUE, space.lms_to_rgb[0].data());
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
