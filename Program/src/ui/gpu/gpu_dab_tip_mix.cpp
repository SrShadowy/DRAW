#include "gpu_dab_state.hpp"

#if QT_CONFIG(opengl)
#include "gpu_dab_tip_mix_shaders.hpp"
#include <utility>

// GpuDabAccelerator::State: a soma da tinta que a ponta carrega, para a mistura dentro da ponta.
// Separado de gpu_dab_state.cpp (teto G5).

namespace Draw {

bool GpuDabAccelerator::State::EnsureTipSumProgram() {
    if (tip_sum_program == 0) {
        tip_sum_program = session.GlContext()->BuildProgram(GpuDab::kFullVertexShader, GpuDab::kTipSumFragment);
        tip_sum_uniforms = Gpu::Uniforms(session.Gl(), tip_sum_program);
    }
    return tip_sum_program != 0;
}

bool GpuDabAccelerator::State::EnsureTipSum() {
    if (!tip_sum.empty()) {
        return true;
    }
    if (!EnsureTipSumProgram()) {
        return false;
    }
    // Do lado do patch até 1×1, dividindo por kTipSumFactor a cada nível (arredondado para cima).
    int32_t side = patch_cells;
    do {
        side = (side + GpuDab::kTipSumFactor - 1) / GpuDab::kTipSumFactor;
        QOpenGLExtraFunctions* gl = session.Gl();
        TipSumLevel level;
        level.side = side;
        level.lo.Reset(gl, session.GlContext()->MakeTexture(GL_RGBA32F, side, side, GL_RGBA, GL_FLOAT, nullptr, false));
        level.hi.Reset(gl, session.GlContext()->MakeTexture(GL_RGBA32F, side, side, GL_RGBA, GL_FLOAT, nullptr, false));
        level.target.Reset(gl, session.GlContext()->MakeTarget(level.lo.Id(), level.hi.Id()));
        const bool ok = static_cast<bool>(level.target);
        tip_sum.push_back(std::move(level));
        if (!ok) {
            DropTipSum();
            return false;
        }
    } while (side > 1);
    return true;
}

void GpuDabAccelerator::State::DropTipSum() {
    tip_sum.clear();
    tip_pull = 0;
}

void GpuDabAccelerator::State::SumTipInk(Vec2 center, double radius) {
    QOpenGLExtraFunctions* gl = session.Gl();
    gl->glUseProgram(tip_sum_program);
    Gpu::Uniforms& u = tip_sum_uniforms;
    gl->glUniform1i(u.At("source_lo"), 0);
    gl->glUniform1i(u.At("source_hi"), 1);
    gl->glUniform1i(u.At("factor"), GpuDab::kTipSumFactor);
    gl->glUniform2f(u.At("origin_from_center"), static_cast<float>(patch_x0 - center.x),
                    static_cast<float>(patch_y0 - center.y));
    gl->glUniform1f(u.At("step_px"), static_cast<float>(patch_step));
    gl->glUniform1f(u.At("radius2"), static_cast<float>(radius * radius));
    GLuint source_lo = patch_lo[current].Id();
    GLuint source_hi = patch_hi[current].Id();
    bool masked = true;   // só o primeiro nível olha o círculo do carimbo
    for (const TipSumLevel& level : tip_sum) {
        gl->glBindFramebuffer(GL_FRAMEBUFFER, level.target.Id());
        gl->glViewport(0, 0, level.side, level.side);
        gl->glActiveTexture(GL_TEXTURE1);
        gl->glBindTexture(GL_TEXTURE_2D, source_hi);
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, source_lo);
        gl->glUniform1i(u.At("masked"), masked ? 1 : 0);
        session.GlContext()->DrawUnitQuad();
        source_lo = level.lo.Id();
        source_hi = level.hi.Id();
        masked = false;
    }
}

void GpuDabAccelerator::State::BindTipMean(Gpu::Uniforms& uniforms, int first_unit) {
    QOpenGLExtraFunctions* gl = session.Gl();
    const bool has_sum = !tip_sum.empty();
    gl->glActiveTexture(GL_TEXTURE0 + first_unit + 1);
    gl->glBindTexture(GL_TEXTURE_2D, has_sum ? tip_sum.back().hi.Id() : 0);
    gl->glActiveTexture(GL_TEXTURE0 + first_unit);
    gl->glBindTexture(GL_TEXTURE_2D, has_sum ? tip_sum.back().lo.Id() : 0);
    gl->glUniform1i(uniforms.At("tip_sum_lo"), first_unit);
    gl->glUniform1i(uniforms.At("tip_sum_hi"), first_unit + 1);
    gl->glUniform1f(uniforms.At("tip_pull"), has_sum ? tip_pull : float{});
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
