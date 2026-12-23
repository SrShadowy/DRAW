#include "gpu_composed_tile.hpp"

#if QT_CONFIG(opengl)

#include "gpu_memory_policy.hpp"
#include "gpu_stroke_shaders.hpp"
#include "../../core/tiles/tile.hpp"

namespace Draw {

namespace {

constexpr int kComposedUnit = 3;   // 0 a 2 são de quem compõe: a camada, as de baixo e as de cima

} // namespace

bool GpuComposedTile::Ensure(Gpu::Context& context) {
    if (target_) {
        return true;
    }
    context_ = &context;
    QOpenGLExtraFunctions* gl = context.Gl();
    if (program_ == 0) {
        program_ = context.BuildProgram(GpuDab::kTileVertexShader, GpuDab::kComposedTileFragmentShader);
        if (program_ == 0) {
            return false;
        }
        uniforms_ = Gpu::Uniforms(gl, program_);
    }
    texture_.Reset(gl, context.MakeTexture(GL_RGBA8, Tile::SIZE, Tile::SIZE, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true));
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl->glGenerateMipmap(GL_TEXTURE_2D);   // os níveis existem antes de a textura virar alvo
    target_.Reset(gl, context.MakeTarget(texture_.Id()));
    if (!target_) {
        texture_.Reset();
    }
    return static_cast<bool>(target_);
}

QMatrix4x4 GpuComposedTile::BindTarget(QPointF corner) {
    QOpenGLExtraFunctions* gl = context_->Gl();
    gl->glBindFramebuffer(GL_FRAMEBUFFER, target_.Id());
    gl->glViewport(0, 0, Tile::SIZE, Tile::SIZE);
    const float left = static_cast<float>(corner.x());
    const float top = static_cast<float>(corner.y());
    QMatrix4x4 to_tile;
    to_tile.ortho(left, left + Tile::SIZE, top, top + Tile::SIZE, -1, 1);
    return to_tile;
}

void GpuComposedTile::Draw(const QMatrix4x4& to_window, const QRectF& on_sheet, bool reduced_levels) {
    QOpenGLExtraFunctions* gl = context_->Gl();
    gl->glActiveTexture(GL_TEXTURE0 + kComposedUnit);
    gl->glBindTexture(GL_TEXTURE_2D, texture_.Id());
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, reduced_levels ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    if (reduced_levels) {
        gl->glGenerateMipmap(GL_TEXTURE_2D);
    }
    gl->glUseProgram(program_);
    gl->glUniform1i(uniforms_.At("composed"), kComposedUnit);
    gl->glUniform1f(uniforms_.At("tile_size"), static_cast<float>(Tile::SIZE));
    gl->glUniformMatrix4fv(uniforms_.At("transform"), 1, GL_FALSE, to_window.constData());
    gl->glUniform2f(uniforms_.At("origin"), static_cast<float>(on_sheet.x()), static_cast<float>(on_sheet.y()));
    gl->glUniform2f(uniforms_.At("extent"), static_cast<float>(on_sheet.width()), static_cast<float>(on_sheet.height()));
    context_->DrawUnitQuad();
}

uint64_t GpuComposedTile::TextureBytes() const noexcept {
    return target_ ? Tile::BYTE_SIZE * Gpu::kMipBytesNumerator / Gpu::kMipBytesDenominator : uint64_t{};
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
