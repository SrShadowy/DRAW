#include "gpu_dab_state.hpp"

#if QT_CONFIG(opengl)
#include "gpu_dab_shaders.hpp"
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
    absorb_program = context->BuildProgram(GpuDab::kFullVertexShader,
                                       std::string(GpuDab::kAbsorbFragmentHead) + GpuDab::kMixSpaceGlsl +
                                           GpuDab::kAbsorbFragmentMain);
    deposit_program = context->BuildProgram(GpuDab::kBoxVertexShader,
                                        std::string(GpuDab::kDepositFragmentHead) + GpuDab::kMixSpaceGlsl +
                                            GpuDab::kDepositFragmentMain);
    absorb = Gpu::Uniforms(gl, absorb_program);
    deposit = Gpu::Uniforms(gl, deposit_program);
    return absorb_program != 0 && deposit_program != 0;
}

bool GpuDabAccelerator::State::EnsureLayer() {
    if (layer != 0 && layer_w == sheet_w && layer_h == sheet_h) {
        return true;
    }
    if (layer != 0) {
        gl->glDeleteFramebuffers(1, &layer_target);
        gl->glDeleteTextures(1, &layer);
    }
    layer = context->MakeTexture(GL_RGBA8, sheet_w, sheet_h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false);
    layer_target = context->MakeTarget(layer, 0);
    layer_w = sheet_w;
    layer_h = sheet_h;
    return layer_target != 0;
}

void GpuDabAccelerator::State::DropPatch() {
    if (patch_cells == 0) {
        return;
    }
    gl->glDeleteFramebuffers(2, patch_target);
    gl->glDeleteTextures(2, patch_lo);
    gl->glDeleteTextures(2, patch_hi);
    patch_cells = 0;
}

bool GpuDabAccelerator::State::EnsurePatch(int32_t extent) {
    const SmudgePatchGrid shape = SmudgePatchGrid::ForExtent(extent);
    if (patch_cells == shape.cells && patch_step == shape.step) {
        return true;
    }
    DropPatch();
    patch_step = shape.step;
    for (int i = 0; i < 2; ++i) {
        patch_lo[i] = context->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT, nullptr, true);
        patch_hi[i] = context->MakeTexture(GL_RGBA32F, shape.cells, shape.cells, GL_RGBA, GL_FLOAT, nullptr, true);
        patch_target[i] = context->MakeTarget(patch_lo[i], patch_hi[i]);
        if (patch_target[i] == 0) {
            return false;
        }
    }
    patch_cells = shape.cells;
    return true;
}

bool GpuDabAccelerator::State::EnsureBoxCopy(int32_t side) {
    if (box_copy != 0 && box_side >= side) {
        return true;
    }
    if (box_copy != 0) {
        gl->glDeleteFramebuffers(1, &box_target);
        gl->glDeleteTextures(1, &box_copy);
    }
    box_copy = context->MakeTexture(GL_RGBA8, side, side, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false);
    box_target = context->MakeTarget(box_copy, 0);
    box_side = side;
    return box_target != 0;
}

// Envia para a textura da camada os ladrilhos de `box` que ainda não foram neste traço (ladrilho
// que não existe = transparente).
void GpuDabAccelerator::State::UploadTiles(const GpuDabBox& box) {
    static const std::vector<uint8_t> kEmptyTile(Tile::BYTE_SIZE, 0);
    const SparseGrid& source = *grid;
    gl->glBindTexture(GL_TEXTURE_2D, layer);
    gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, Tile::SIZE);
    uint64_t sent = 0;
    for (int32_t ty = box.y0 / Tile::SIZE; ty * Tile::SIZE < box.y1; ++ty) {
        for (int32_t tx = box.x0 / Tile::SIZE; tx * Tile::SIZE < box.x1; ++tx) {
            if (!uploaded.insert(TileKey(tx, ty)).second) {
                continue;
            }
            const Tile* tile = source.GetTile(tx, ty);
            const void* pixels = tile ? static_cast<const void*>(tile->Data()) : kEmptyTile.data();
            const int32_t width = std::min<int32_t>(Tile::SIZE, sheet_w - tx * Tile::SIZE);
            const int32_t height = std::min<int32_t>(Tile::SIZE, sheet_h - ty * Tile::SIZE);
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, tx * Tile::SIZE, ty * Tile::SIZE, width, height, GL_RGBA,
                                GL_UNSIGNED_BYTE, pixels);
            ++sent;
        }
    }
    gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    Gpu::Settings::CountUploadedTiles(Gpu::Front::Stamp, sent);
}

void GpuDabAccelerator::State::ReportTextureBytes() const {
    const uint64_t layer_bytes = static_cast<uint64_t>(layer_w) * layer_h * kBytesPerPixel;
    const uint64_t box_bytes = static_cast<uint64_t>(box_side) * box_side * kBytesPerPixel;
    const uint64_t patch_bytes = static_cast<uint64_t>(patch_cells) * patch_cells * kPatchBytesPerCell;
    Gpu::Settings::SetTextureBytes(Gpu::Front::Stamp, layer_bytes + box_bytes + patch_bytes);
}

GLuint GpuDabAccelerator::State::MaskTexture(const BrushTip& mask) {
    GLuint& texture = masks[&mask];
    if (texture == 0) {
        texture = context->MakeTexture(GL_R8, mask.Width(), mask.Height(), GL_RED, GL_UNSIGNED_BYTE, mask.Mask().data(),
                                   false);
    }
    return texture;
}

void GpuDabAccelerator::State::DropMasks() {
    for (const auto& [mask, texture] : masks) {
        gl->glDeleteTextures(1, &texture);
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
    gl->glUniform1i(uniforms.At("mix_mode"), static_cast<int>(mode));
    gl->glUniform3fv(uniforms.At("band_weights"), kMixBands, weights);
    gl->glUniform3fv(uniforms.At("bands_to_rgb"), kMixBands, back);
    gl->glUniform1f(uniforms.At("reflectance_floor"), space.reflectance_floor);
    // As matrizes estão por linhas: GL_TRUE pede a transposição na entrada.
    gl->glUniformMatrix3fv(uniforms.At("rgb_to_lms"), 1, GL_TRUE, space.rgb_to_lms[0].data());
    gl->glUniformMatrix3fv(uniforms.At("lms_to_rgb"), 1, GL_TRUE, space.lms_to_rgb[0].data());
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
