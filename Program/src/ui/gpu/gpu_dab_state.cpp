#include "gpu_dab_state.hpp"

#if QT_CONFIG(opengl)
#include "gpu_dab_blur_shader.hpp"
#include "gpu_dab_paint_shader.hpp"
#include "gpu_dab_smudge_shader.hpp"
#include "../../brush/brush_tip.hpp"
#include "../../core/tiles/sparse_grid.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <string>

namespace Draw {

GpuDabAccelerator::State::Family GpuDabAccelerator::State::FamilyOf(const BrushParams& params) noexcept {
    // Pincel que carrega tinta deposita pelo patch, como o dedo, em qualquer dos modos.
    if (UsesCarryInk(params)) {
        return Family::SmudgeMix;
    }
    switch (params.mode) {
        case BrushPaintMode::Color:
        case BrushPaintMode::Brush:
        case BrushPaintMode::WaterColor:
            return Family::PaintInk;
        case BrushPaintMode::Marker:
            return Family::PaintMarker;
        case BrushPaintMode::Blur:
            return Family::Blur;
        case BrushPaintMode::Smudge: {
            const bool plain = params.mix_mode == ColorMixMode::Regular && params.smudge_paint <= 0 &&
                               params.smudge_tip_mix <= 0;
            return plain ? Family::SmudgePlain : Family::SmudgeMix;
        }
        default:
            return Family::None;
    }
}

const char* GpuDabAccelerator::State::PaintComboReason(const BrushParams& params) noexcept {
    const Family family = FamilyOf(params);
    if ((family == Family::PaintInk || family == Family::PaintMarker) &&
        params.mix_mode == ColorMixMode::Regular) {
        return DRAW_UI_TEXT("Draw::UiText", "modo de pintura sem mistura de pigmento: o processador é mais rápido");
    }
    return nullptr;
}

bool GpuDabAccelerator::State::EnsurePrograms() {
    if (programs_tried) {
        return absorb_mix.id != 0 && absorb_plain.id != 0 && deposit_smudge_mix.id != 0 &&
               deposit_smudge_plain.id != 0 && deposit_blur.id != 0 && deposit_paint_ink.id != 0 &&
               deposit_paint_marker.id != 0;
    }
    programs_tried = true;
    auto build = [this](const char* vertex, std::string fragment, Program& program) {
        program.id = session.GlContext()->BuildProgram(vertex, fragment);
        program.uniforms = Gpu::Uniforms(session.Gl(), program.id);
        return program.id != 0;
    };
    bool ok = true;
    ok = build(GpuDab::kFullVertexShader, GpuDab::AbsorbMixFragment(), absorb_mix) && ok;
    ok = build(GpuDab::kFullVertexShader, GpuDab::AbsorbPlainFragment(), absorb_plain) && ok;
    ok = build(GpuDab::kBoxVertexShader, GpuDab::SmudgeMixDepositFragment(), deposit_smudge_mix) && ok;
    ok = build(GpuDab::kBoxVertexShader, GpuDab::SmudgePlainDepositFragment(), deposit_smudge_plain) && ok;
    ok = build(GpuDab::kBoxVertexShader, GpuDab::BlurFragment(), deposit_blur) && ok;
    ok = build(GpuDab::kBoxVertexShader, GpuDab::PaintFragment(false), deposit_paint_ink) && ok;
    ok = build(GpuDab::kBoxVertexShader, GpuDab::PaintFragment(true), deposit_paint_marker) && ok;
    return ok;
}

void GpuDabAccelerator::State::DropPatch() {
    for (int i = 0; i < 2; ++i) {
        patch_target[i].Reset();
        patch_lo[i].Reset();
        patch_hi[i].Reset();
    }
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
    QOpenGLExtraFunctions* gl = session.Gl();
    for (int i = 0; i < 2; ++i) {
        patch_lo[i].Reset(gl,
                          session.GlContext()->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT,
                                                           nullptr, true));
        patch_hi[i].Reset(gl,
                          session.GlContext()->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT,
                                                           nullptr, true));
        patch_target[i].Reset(gl, session.GlContext()->MakeTarget(patch_lo[i].Id(), patch_hi[i].Id()));
        if (!patch_target[i]) {
            DropPatch();
            return false;
        }
    }
    patch_cells = shape.cells;
    return true;
}

bool GpuDabAccelerator::State::ReserveStroke(const BrushParams& params, int64_t box_side) {
    if (!session.ReserveCopies(box_side)) {
        return false;
    }
    const Family family = FamilyOf(params);
    if (family != Family::SmudgePlain && family != Family::SmudgeMix) {
        return true;   // sem patch: só olha o destino
    }
    return EnsurePatch(SmudgePatchExtent(params)) &&
           (family == Family::SmudgePlain || params.smudge_tip_mix <= 0 || EnsureTipSum());
}

void GpuDabAccelerator::State::ReportTextureBytes() const {
    const uint64_t patch_bytes = static_cast<uint64_t>(patch_cells) * patch_cells * kPatchBytesPerCell;
    Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp,
                                   session.TextureBytes() + patch_bytes + selection.TextureBytes());
}

GLuint GpuDabAccelerator::State::MaskTexture(const BrushTip& mask) {
    Gpu::Texture& texture = masks[&mask];
    if (!texture) {
        QOpenGLExtraFunctions* gl = session.Gl();
        texture.Reset(gl, session.GlContext()->MakeTexture(GL_R8, mask.Width(), mask.Height(), GL_RED,
                                                           GL_UNSIGNED_BYTE, mask.Mask().data(), false));
    }
    return texture.Id();
}

void GpuDabAccelerator::State::DropMasks() { masks.clear(); }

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
