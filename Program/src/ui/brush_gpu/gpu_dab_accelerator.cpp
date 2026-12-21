#include "gpu_dab_accelerator.hpp"
#include "gpu_dab_state.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../gpu/gpu_status.hpp"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Draw {

namespace {

// Extremos de uma fração: nada e tudo.
constexpr double kNone = 0;
constexpr double kAll = 1;

} // namespace

void GpuDabAccelerator::SetEnabled(bool enabled) noexcept { Gpu::Settings::SetStampEnabled(enabled); }

bool GpuDabAccelerator::IsEnabled() noexcept { return Gpu::Settings::StampEnabled(); }

GpuDabAccelerator* GpuDabAccelerator::Shared() {
    // Sai junto com o QCoreApplication: o contexto de OpenGL não pode sobreviver à plataforma gráfica.
    static GpuDabAccelerator* shared = nullptr;
    if (!IsEnabled() || !QCoreApplication::instance()) {
        return nullptr;
    }
    if (!shared) {
        shared = new GpuDabAccelerator();
        qAddPostRoutine([]() {
            delete shared;
            shared = nullptr;
        });
    }
    return shared;
}

#if QT_CONFIG(opengl)

GpuDabAccelerator::GpuDabAccelerator() : state_(std::make_unique<State>()) {}
GpuDabAccelerator::~GpuDabAccelerator() = default;

bool GpuDabAccelerator::BeginStroke(const BrushParams& params, const Canvas& canvas, SparseGrid& grid) {
    State& s = *state_;
    s.context = Gpu::Context::Shared();
    if (!s.context || !s.context->OnOwnThread() || !s.context->MakeCurrent()) {
        Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, QStringLiteral("OpenGL indisponível ou thread incompatível"));
        return false;
    }
    s.gl = s.context->Gl();
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    const int64_t box = static_cast<int64_t>(std::ceil(params.size * kTipDiagonal)) + kBoxSlackPx;
    const int64_t patch_side = std::min<int64_t>(box, kSmudgePatchMaxCells);
    const int64_t bytes = int64_t{width} * height * kBytesPerPixel + box * box * kBytesPerPixel +
                          patch_side * patch_side * kPatchBytesPerCell;
    if (width <= 0 || height <= 0 || width > s.context->MaxTextureSide() || height > s.context->MaxTextureSide() ||
        box > s.context->MaxTextureSide() || bytes > kMaxStrokeBytes || !s.EnsurePrograms()) {
        Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, QStringLiteral("limite da placa ou recurso recusado"));
        return false;
    }
    s.grid = &grid;
    s.sheet_w = width;
    s.sheet_h = height;
    if (!s.EnsureLayer()) {
        Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, QStringLiteral("textura da camada recusada"));
        return false;
    }
    s.uploaded.clear();
    s.touched.clear();
    s.pending = GpuDabBox{};
    Gpu::Settings::SetStampStatus(Gpu::Backend::OpenGl, QStringLiteral("ativo"));
    return true;
}

void GpuDabAccelerator::AbsorbMixPatch(const MixPatchAbsorb& absorb) {
    State& s = *state_;
    if (!s.context || !s.context->MakeCurrent() || !s.EnsurePatch(absorb.extent)) {
        return;
    }
    QOpenGLExtraFunctions* gl = s.gl;
    const int32_t side = s.patch_step * s.patch_cells;
    s.patch_x0 = static_cast<int32_t>(std::floor(absorb.center.x)) - side / 2;
    s.patch_y0 = static_cast<int32_t>(std::floor(absorb.center.y)) - side / 2;
    s.UploadTiles(GpuDabBox{std::clamp(s.patch_x0, 0, s.sheet_w - 1), std::clamp(s.patch_y0, 0, s.sheet_h - 1),
                      std::clamp(s.patch_x0 + side, 1, s.sheet_w), std::clamp(s.patch_y0 + side, 1, s.sheet_h)});

    const int next = 1 - s.current;
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.patch_target[next]);
    gl->glViewport(0, 0, s.patch_cells, s.patch_cells);
    gl->glUseProgram(s.absorb_program);
    gl->glActiveTexture(GL_TEXTURE2);
    gl->glBindTexture(GL_TEXTURE_2D, s.patch_hi[s.current]);
    gl->glActiveTexture(GL_TEXTURE1);
    gl->glBindTexture(GL_TEXTURE_2D, s.patch_lo[s.current]);
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, s.layer);
    Gpu::Uniforms& u = s.absorb;
    gl->glUniform1i(u.At("layer"), 0);
    gl->glUniform1i(u.At("previous_lo"), 1);
    gl->glUniform1i(u.At("previous_hi"), 2);
    gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
    gl->glUniform1i(u.At("step_px"), s.patch_step);
    gl->glUniform1f(u.At("keep"), static_cast<float>(std::clamp(absorb.keep, kNone, kAll)));
    s.SetMixSpace(u, absorb.mode);
    const MixVector load = EncodeMix(absorb.mode, absorb.load_color);
    gl->glUniform1f(u.At("load_amount"), static_cast<float>(std::clamp(absorb.load_amount, kNone, kAll)));
    gl->glUniform1f(u.At("load_alpha"), static_cast<float>(absorb.load_color.a) / kChannelMax);
    gl->glUniform4f(u.At("load_lo"), load[0], load[1], load[2], load[3]);
    gl->glUniform2f(u.At("load_hi"), load[4], load[5]);
    s.context->DrawUnitQuad();
    s.current = next;
}

void GpuDabAccelerator::Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) {
    State& s = *state_;
    if (work.empty() || s.patch_cells == 0 || !s.context || !s.context->MakeCurrent()) {
        return;
    }
    GpuDabBox box;
    for (const TileWorkItem& item : work) {
        box.Include(GpuDabBox{item.start_x, item.start_y, item.end_x + 1, item.end_y + 1});
        // Vários carimbos do mesmo passo tocam o mesmo ladrilho em trechos diferentes: vale a união.
        const auto [slot, is_new] = s.touched.try_emplace(TileKey(item.tx, item.ty), item);
        if (!is_new) {
            slot->second.start_x = std::min(slot->second.start_x, item.start_x);
            slot->second.start_y = std::min(slot->second.start_y, item.start_y);
            slot->second.end_x = std::max(slot->second.end_x, item.end_x);
            slot->second.end_y = std::max(slot->second.end_y, item.end_y);
            slot->second.tile = item.tile;
        }
    }
    if (!s.EnsureBoxCopy(std::max(box.Width(), box.Height()))) {
        return;
    }
    s.UploadTiles(box);
    QOpenGLExtraFunctions* gl = s.gl;
    // O destino de antes do carimbo: a caixa da camada copiada para o canto da textura auxiliar.
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, s.layer_target);
    gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s.box_target);
    gl->glBlitFramebuffer(box.x0, box.y0, box.x1, box.y1, 0, 0, box.Width(), box.Height(), GL_COLOR_BUFFER_BIT,
                          GL_NEAREST);

    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.layer_target);
    gl->glViewport(0, 0, s.sheet_w, s.sheet_h);
    gl->glUseProgram(s.deposit_program);
    const BrushParams& params = *ctx.params;
    Gpu::Uniforms& u = s.deposit;
    const GLuint tip = params.custom_tip ? s.MaskTexture(*params.custom_tip) : 0;
    const GLuint grain = params.texture ? s.MaskTexture(*params.texture) : 0;
    const GLuint units[] = {s.box_copy, s.patch_lo[s.current], s.patch_hi[s.current], tip, grain};
    const char* const names[] = {"destination", "patch_lo", "patch_hi", "tip", "grain"};
    for (int unit = 4; unit >= 0; --unit) {
        gl->glActiveTexture(GL_TEXTURE0 + unit);
        gl->glBindTexture(GL_TEXTURE_2D, units[unit]);
        gl->glUniform1i(u.At(names[unit]), unit);
    }
    gl->glUniform4f(u.At("box"), static_cast<float>(box.x0), static_cast<float>(box.y0),
                    static_cast<float>(box.x1), static_cast<float>(box.y1));
    gl->glUniform2f(u.At("target"), static_cast<float>(s.sheet_w), static_cast<float>(s.sheet_h));
    gl->glUniform2i(u.At("destination_origin"), box.x0, box.y0);
    gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
    gl->glUniform1i(u.At("patch_step"), s.patch_step);
    gl->glUniform1i(u.At("patch_cells"), s.patch_cells);
    gl->glUniform2f(u.At("center"), static_cast<float>(ctx.pos.x), static_cast<float>(ctx.pos.y));
    gl->glUniform1f(u.At("r_outer"), static_cast<float>(ctx.r_outer));
    gl->glUniform1f(u.At("r_inner2"), static_cast<float>(ctx.r_inner2));
    gl->glUniform1f(u.At("fade"), static_cast<float>(ctx.fade_range));
    gl->glUniform1f(u.At("dab_alpha"), static_cast<float>(ctx.dab_alpha));
    gl->glUniform1i(u.At("custom_tip"), tip != 0 ? 1 : 0);
    gl->glUniform4f(u.At("tip_frame"), static_cast<float>(ctx.cos_ang), static_cast<float>(ctx.sin_ang),
                    static_cast<float>(ctx.inv_radius), static_cast<float>(ctx.inv_roundness));
    gl->glUniform1i(u.At("has_texture"), grain != 0 ? 1 : 0);
    gl->glUniform2i(u.At("grain_offset"), ctx.texture_dx, ctx.texture_dy);
    gl->glUniform1i(u.At("grain_subtract"), params.texture_mode == BrushTextureMode::Subtract ? 1 : 0);
    gl->glUniform1f(u.At("grain_strength"), static_cast<float>(ctx.texture_strength));
    gl->glUniform1ui(u.At("dab_index"), ctx.dab_index);
    s.SetMixSpace(u, params.mix_mode);
    s.context->DrawUnitQuad();
    s.pending.Include(box);
}

void GpuDabAccelerator::Flush() {
    State& s = *state_;
    if (s.pending.Empty() || !s.context || !s.context->MakeCurrent()) {
        return;
    }
    const GpuDabBox box = s.pending;
    s.readback.resize(static_cast<size_t>(box.Width()) * box.Height() * kBytesPerPixel);
    s.gl->glBindFramebuffer(GL_FRAMEBUFFER, s.layer_target);
    s.gl->glReadPixels(box.x0, box.y0, box.Width(), box.Height(), GL_RGBA, GL_UNSIGNED_BYTE, s.readback.data());
    const size_t row_bytes = static_cast<size_t>(box.Width()) * kBytesPerPixel;
    for (const auto& [key, item] : s.touched) {
        Color32* tile = item.tile->Data();
        for (int32_t y = item.start_y; y <= item.end_y; ++y) {
            const uint8_t* from = s.readback.data() + static_cast<size_t>(y - box.y0) * row_bytes +
                                  static_cast<size_t>(item.start_x - box.x0) * kBytesPerPixel;
            Color32* to = tile + static_cast<size_t>(y - item.tile_top) * Tile::SIZE + (item.start_x - item.tile_left);
            std::memcpy(to, from, static_cast<size_t>(item.end_x - item.start_x + 1) * kBytesPerPixel);
        }
        item.tile->MarkDirty();
    }
    s.touched.clear();
    s.pending = GpuDabBox{};
}

void GpuDabAccelerator::EndStroke() {
    State& s = *state_;
    Flush();
    if (s.context && s.context->MakeCurrent()) {
        // O patch pode ter centenas de MB e as máscaras são do pincel deste traço: saem agora. A
        // textura da camada fica para o próximo traço na mesma folha.
        s.DropPatch();
        s.DropMasks();
    }
    s.uploaded.clear();
    s.grid = nullptr;
}

#else // sem OpenGL neste Qt: nenhum traço é aceito

struct GpuDabAccelerator::State {};
GpuDabAccelerator::GpuDabAccelerator() : state_(std::make_unique<State>()) {}
GpuDabAccelerator::~GpuDabAccelerator() = default;
bool GpuDabAccelerator::BeginStroke(const BrushParams&, const Canvas&, SparseGrid&) { return false; }
void GpuDabAccelerator::AbsorbMixPatch(const MixPatchAbsorb&) {}
void GpuDabAccelerator::Stamp(const DabContext&, const std::vector<TileWorkItem>&) {}
void GpuDabAccelerator::Flush() {}
void GpuDabAccelerator::EndStroke() {}

#endif // QT_CONFIG(opengl)

} // namespace Draw
