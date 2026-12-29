#include "gpu_dab_state.hpp"
#include "../../core/canvas/canvas.hpp"

#include <algorithm>
#include <cmath>

// GpuDabAccelerator: um carimbo na placa — a absorção do patch de tinta e o depósito na camada,
// com o programa da família do pincel. Separado de gpu_dab_accelerator.cpp (teto G5), que fica
// com a vida do traço e a decisão de aceitar.

namespace Draw {

#if QT_CONFIG(opengl)

namespace {

// Extremos de uma fração: nada e tudo.
constexpr double kNone = 0;
constexpr double kAll = 1;

// Unidades de textura: as comuns dos programas de depósito e as auxiliares de cada família.
constexpr int kDepositPatchLoUnit = 1;
constexpr int kDepositPatchHiUnit = 2;
constexpr int kDepositTipUnit = 3;
constexpr int kDepositGrainUnit = 4;
constexpr int kAbsorbTipMeanUnit = 3;
constexpr int kDepositTipMeanUnit = 5;
constexpr int kDepositSelectionUnit = 7;

} // namespace

void GpuDabAccelerator::AbsorbMixPatch(const MixPatchAbsorb& absorb) {
    State& s = *state_;
    if (!s.session.MakeCurrent() || !s.EnsurePatch(absorb.extent)) {
        return;
    }
    s.ReportTextureBytes();
    QOpenGLExtraFunctions* gl = s.session.Gl();
    const int32_t sheet_w = s.session.Width();
    const int32_t sheet_h = s.session.Height();
    const int32_t side = s.patch_step * s.patch_cells;
    s.patch_x0 = static_cast<int32_t>(std::floor(absorb.center.x)) - side / 2;
    s.patch_y0 = static_cast<int32_t>(std::floor(absorb.center.y)) - side / 2;
    s.session.UploadTiles(Gpu::Box{std::clamp(s.patch_x0, 0, sheet_w - 1), std::clamp(s.patch_y0, 0, sheet_h - 1),
                                   std::clamp(s.patch_x0 + side, 1, sheet_w), std::clamp(s.patch_y0 + side, 1, sheet_h)});

    const int next = 1 - s.current;
    State::Program& program = absorb.plain ? s.absorb_plain : s.absorb_mix;
    if (program.id == 0) {
        return;
    }
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.patch_target[next].Id());
    gl->glViewport(0, 0, s.patch_cells, s.patch_cells);
    gl->glUseProgram(program.id);
    Gpu::Uniforms& u = program.uniforms;
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, s.session.LayerTexture());
    gl->glActiveTexture(GL_TEXTURE1);
    gl->glBindTexture(GL_TEXTURE_2D, s.patch_lo[s.current].Id());
    gl->glUniform1i(u.At("layer"), 0);
    gl->glUniform1i(u.At("previous_lo"), 1);
    gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
    gl->glUniform1i(u.At("step_px"), s.patch_step);
    gl->glUniform1f(u.At("keep"), static_cast<float>(std::clamp(absorb.keep, kNone, kAll)));
    if (!absorb.plain) {
        gl->glActiveTexture(GL_TEXTURE2);
        gl->glBindTexture(GL_TEXTURE_2D, s.patch_hi[s.current].Id());
        gl->glUniform1i(u.At("previous_hi"), 2);
        s.SetMixSpace(u, absorb.mode);
        const MixVector load = EncodeMix(absorb.mode, absorb.load_color);
        gl->glUniform1f(u.At("load_amount"), static_cast<float>(std::clamp(absorb.load_amount, kNone, kAll)));
        gl->glUniform1f(u.At("load_alpha"), static_cast<float>(absorb.load_color.a) / Gpu::kChannelMax);
        gl->glUniform4f(u.At("load_lo"), load[0], load[1], load[2], load[3]);
        gl->glUniform2f(u.At("load_hi"), load[4], load[5]);
        // O patch lido aqui ainda deve a mistura dentro da ponta do carimbo anterior.
        s.BindTipMean(u, kAbsorbTipMeanUnit);
    }
    s.session.GlContext()->DrawUnitQuad();
    s.current = next;
    // A mistura deste carimbo: soma agora a tinta sob a ponta; o puxão fica para quem ler o patch.
    s.tip_pull = 0;
    if (!absorb.plain && absorb.tip_mix > 0 && s.EnsureTipSum()) {
        s.SumTipInk(absorb.center, absorb.tip_radius);
        s.tip_pull = static_cast<float>(std::clamp(absorb.tip_mix, kNone, kAll));
    }
}

void GpuDabAccelerator::Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) {
    State& s = *state_;
    const BrushParams& params = *ctx.params;
    const State::Family family = State::FamilyOf(params);
    const bool blurs = family == State::Family::Blur;
    // O Desfoque e os modos de pintura não têm patch: a conta deles só olha o destino.
    const bool uses_patch = family == State::Family::SmudgePlain || family == State::Family::SmudgeMix;
    if (family == State::Family::None || work.empty() || (uses_patch && s.patch_cells == 0) ||
        !s.session.MakeCurrent()) {
        return;
    }
    State::Program* program = nullptr;
    switch (family) {
        case State::Family::SmudgePlain: program = &s.deposit_smudge_plain; break;
        case State::Family::SmudgeMix: program = &s.deposit_smudge_mix; break;
        case State::Family::Blur: program = &s.deposit_blur; break;
        case State::Family::PaintInk: program = &s.deposit_paint_ink; break;
        case State::Family::PaintMarker: program = &s.deposit_paint_marker; break;
        case State::Family::None: return;
    }
    if (program == nullptr || program->id == 0) {
        return;
    }
    Gpu::Box box;
    for (const TileWorkItem& item : work) {
        box.Include(Gpu::Box{item.start_x, item.start_y, item.end_x + 1, item.end_y + 1});
    }
    s.selection.UploadTiles(box);
    // O destino de antes do carimbo: a caixa da camada copiada para o canto de uma textura auxiliar.
    // O Desfoque lê também os vizinhos de fora da caixa: a cópia leva um pixel a mais de cada lado.
    const int32_t margin = blurs ? 1 : 0;
    const Gpu::Box copied{std::max(box.x0 - margin, 0), std::max(box.y0 - margin, 0),
                          std::min(box.x1 + margin, s.session.Width()), std::min(box.y1 + margin, s.session.Height())};
    s.session.UploadTiles(copied);
    const GLuint destination = s.session.CopyBox(copied);
    if (destination == 0) {
        return;
    }
    QOpenGLExtraFunctions* gl = s.session.Gl();
    s.session.BindLayerTarget();
    gl->glUseProgram(program->id);
    Gpu::Uniforms& u = program->uniforms;
    const GLuint tip = params.custom_tip ? s.MaskTexture(*params.custom_tip) : 0;
    const GLuint grain = params.texture ? s.MaskTexture(*params.texture) : 0;

    // Comuns a todas as famílias (destino, ponta, textura, cobertura e seleção).
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, destination);
    gl->glUniform1i(u.At("destination"), 0);
    if (tip != 0) {
        gl->glActiveTexture(GL_TEXTURE0 + kDepositTipUnit);
        gl->glBindTexture(GL_TEXTURE_2D, tip);
        gl->glUniform1i(u.At("tip"), kDepositTipUnit);
    }
    if (grain != 0) {
        gl->glActiveTexture(GL_TEXTURE0 + kDepositGrainUnit);
        gl->glBindTexture(GL_TEXTURE_2D, grain);
        gl->glUniform1i(u.At("grain"), kDepositGrainUnit);
    }
    gl->glUniform4f(u.At("box"), static_cast<float>(box.x0), static_cast<float>(box.y0),
                    static_cast<float>(box.x1), static_cast<float>(box.y1));
    gl->glUniform2f(u.At("target"), static_cast<float>(s.session.Width()), static_cast<float>(s.session.Height()));
    gl->glUniform2i(u.At("destination_origin"), copied.x0, copied.y0);
    gl->glUniform2f(u.At("center"), static_cast<float>(ctx.pos.x), static_cast<float>(ctx.pos.y));
    gl->glUniform1f(u.At("r_outer"), static_cast<float>(ctx.r_outer));
    gl->glUniform1f(u.At("r_inner2"), static_cast<float>(ctx.r_inner2));
    gl->glUniform1f(u.At("fade"), static_cast<float>(ctx.fade_range));
    gl->glUniform1f(u.At("dab_alpha"), static_cast<float>(ctx.dab_alpha));
    gl->glUniform1i(u.At("custom_tip"), tip != 0 ? 1 : 0);
    if (tip != 0) {
        gl->glUniform4f(u.At("tip_frame"), static_cast<float>(ctx.cos_ang), static_cast<float>(ctx.sin_ang),
                        static_cast<float>(ctx.inv_radius), static_cast<float>(ctx.inv_roundness));
    }
    gl->glUniform1i(u.At("has_texture"), grain != 0 ? 1 : 0);
    if (grain != 0) {
        gl->glUniform2i(u.At("grain_offset"), ctx.texture_dx, ctx.texture_dy);
        gl->glUniform1i(u.At("grain_subtract"), params.texture_mode == BrushTextureMode::Subtract ? 1 : 0);
        gl->glUniform1f(u.At("grain_strength"), static_cast<float>(ctx.texture_strength));
    }
    gl->glUniform1ui(u.At("dab_index"), ctx.dab_index);
    gl->glUniform1i(u.At("lock_alpha"), ctx.lock_alpha ? 1 : 0);
    gl->glUniform1i(u.At("selection_shape"), static_cast<int>(s.selection.Shape()));
    if (s.selection.Shape() != Gpu::SelectionShape::None) {
        const Gpu::Box& selected = s.selection.Bounds();
        gl->glUniform4i(u.At("selection_bounds"), selected.x0, selected.y0, selected.x1, selected.y1);
    }
    if (s.selection.Shape() == Gpu::SelectionShape::Mask) {
        gl->glActiveTexture(GL_TEXTURE0 + kDepositSelectionUnit);
        gl->glBindTexture(GL_TEXTURE_2D, s.selection.Texture());
        gl->glUniform1i(u.At("selection_mask"), kDepositSelectionUnit);
    }

    // O que só a família usa.
    if (family == State::Family::SmudgeMix) {
        gl->glActiveTexture(GL_TEXTURE0 + kDepositPatchLoUnit);
        gl->glBindTexture(GL_TEXTURE_2D, s.patch_lo[s.current].Id());
        gl->glUniform1i(u.At("patch_lo"), kDepositPatchLoUnit);
        gl->glActiveTexture(GL_TEXTURE0 + kDepositPatchHiUnit);
        gl->glBindTexture(GL_TEXTURE_2D, s.patch_hi[s.current].Id());
        gl->glUniform1i(u.At("patch_hi"), kDepositPatchHiUnit);
        gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
        gl->glUniform1i(u.At("patch_step"), s.patch_step);
        gl->glUniform1i(u.At("patch_cells"), s.patch_cells);
        s.BindTipMean(u, kDepositTipMeanUnit);
        s.SetMixSpace(u, params.mix_mode);
    } else if (family == State::Family::SmudgePlain) {
        gl->glActiveTexture(GL_TEXTURE0 + kDepositPatchLoUnit);
        gl->glBindTexture(GL_TEXTURE_2D, s.patch_lo[s.current].Id());
        gl->glUniform1i(u.At("patch_lo"), kDepositPatchLoUnit);
        gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
        gl->glUniform1i(u.At("patch_step"), s.patch_step);
        gl->glUniform1i(u.At("patch_cells"), s.patch_cells);
    } else if (family == State::Family::Blur) {
        gl->glUniform2i(u.At("sheet_size"), s.session.Width(), s.session.Height());
    } else {
        s.SetMixSpace(u, params.mix_mode);
        s.SetPaintInk(u, ctx, family == State::Family::PaintMarker);
    }
    s.session.GlContext()->DrawUnitQuad();
    s.queue.Submit(gl, int64_t{box.x1 - box.x0} * (box.y1 - box.y0));
    // Só depois de desenhar: os ladrilhos deste carimbo passam a estar atrasados na memória.
    for (const TileWorkItem& item : work) {
        s.session.MarkAhead(Gpu::TileRegion{item.tile, item.tx, item.ty, item.start_x, item.start_y, item.end_x,
                                            item.end_y});
    }
    s.session.StampDone();
}

#else // sem OpenGL neste Qt: nenhum traço é aceito

void GpuDabAccelerator::AbsorbMixPatch(const MixPatchAbsorb&) {}
void GpuDabAccelerator::Stamp(const DabContext&, const std::vector<TileWorkItem>&) {}

#endif // QT_CONFIG(opengl)

} // namespace Draw
