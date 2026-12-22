#include "gpu_dab_accelerator.hpp"
#include "gpu_dab_state.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../gpu/gpu_status.hpp"

#include <QCoreApplication>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace Draw {

namespace {

// Extremos de uma fração: nada e tudo.
constexpr double kNone = 0;
constexpr double kAll = 1;

// Unidades de textura além das que cada programa já usa (absorção: 0–2; depósito: 0–4).
constexpr int kAbsorbTipMeanUnit = 3;
constexpr int kDepositTipMeanUnit = 5;
constexpr int kDepositSelectionUnit = 7;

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

// O que os programas da placa fazem hoje: o dedo simples e o dedo com patch de mistura nos três
// espaços, o pincel que carrega tinta (o mesmo patch e o mesmo depósito), com ou sem tinta própria, com ou sem mistura dentro da ponta, ponta redonda ou customizada, textura e as
// variações por carimbo (que chegam prontas no contexto do carimbo), respeitando a seleção e a
// transparência travada. Cada item tem prova no teste GpuDab.
DabFeatures GpuDabAccelerator::Capabilities() const noexcept {
    return DabFeature::ModeColor | DabFeature::ModeBrush | DabFeature::ModeWaterColor | DabFeature::ModeMarker |
           DabFeature::ModeBlur | DabFeature::SmudgePlain | DabFeature::SmudgeMixPatch | DabFeature::MixPerceptual | DabFeature::MixPigment |
           DabFeature::PaintLoad | DabFeature::CarryInk | DabFeature::TipMix | DabFeature::CustomTip | DabFeature::Texture |
           DabFeature::DabVariation | DabFeature::Selection | DabFeature::LockedAlpha;
}

// O motor nem ofereceu o traço: o estado mostra o que faltou em vez de ficar com o do traço anterior.
void GpuDabAccelerator::StrokeDeclined(DabFeatures missing) {
    Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu,
                                  QStringLiteral("fora do acelerador: %1").arg(QString::fromUtf8(FirstFeatureName(missing))));
}

#if QT_CONFIG(opengl)


// O traço fica no processador: registra o motivo e devolve false (o que BeginStroke devolve).
bool GpuDabAccelerator::Refuse(const QString& reason) {
    Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, reason);
    return false;
}

bool GpuDabAccelerator::BeginStroke(const BrushParams& params, const Canvas& canvas, SparseGrid& grid) {
    State& s = *state_;
    s.idle_timer.stop();   // voltou a pintar: o que estava guardado vai ser usado
    // Modo de pintura com a mistura comum: o processador já faz esse carimbo em poucos
    // milissegundos mesmo com pincel gigante, e a placa não ganha dele (medido: docs/GPU.md,
    // "Modos de pintura"). Só o que mistura fora do sRGB (pigmento, perceptual) vem para cá.
    if (State::PaintModeOf(params) != 0 && params.mix_mode == ColorMixMode::Regular) {
        return Refuse(QStringLiteral("modo de pintura sem mistura de pigmento: o processador é mais rápido"));
    }
    // O que o carimbo pede além da camada: a caixa do maior carimbo, o patch de tinta e a máscara
    // da seleção, se houver.
    const int64_t box = static_cast<int64_t>(std::ceil(params.size * kTipDiagonal)) + kBoxSlackPx;
    const int64_t patch_side = std::min<int64_t>(box, kSmudgePatchMaxCells);
    const int64_t tool_bytes =
        box * box * Gpu::kBytesPerPixel + patch_side * patch_side * kPatchBytesPerCell +
        Gpu::SelectionMask::BytesFor(canvas.GetSelection(), canvas.Width(), canvas.Height());
    const QString refusal = s.session.Begin(canvas, grid, tool_bytes, box);
    if (!refusal.isEmpty()) {
        return Refuse(refusal);
    }
    if (!s.EnsurePrograms()) {
        return Refuse(QStringLiteral("os programas da placa não compilaram (ver o log)"));
    }
    if (!s.selection.Prepare(*s.session.GlContext(), canvas.GetSelection(), canvas.Width(), canvas.Height())) {
        return Refuse(QStringLiteral("a placa recusou a textura da seleção"));
    }
    s.tip_pull = 0;
    // A camada residente é pedida por traço e só vale se a placa também aceitar mostrá-la.
    const Layer* wanted = std::exchange(s.resident_layer, nullptr);
    const bool resident = wanted != nullptr && s.session.BeginResident(canvas, *wanted);
    s.ReportTextureBytes();
    Gpu::Settings::SetStampStatus(Gpu::Backend::OpenGl, resident ? QStringLiteral("ativo, camada na placa")
                                                                 : QStringLiteral("ativo"));
    return true;
}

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
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.patch_target[next]);
    gl->glViewport(0, 0, s.patch_cells, s.patch_cells);
    gl->glUseProgram(s.absorb_program);
    gl->glActiveTexture(GL_TEXTURE2);
    gl->glBindTexture(GL_TEXTURE_2D, s.patch_hi[s.current]);
    gl->glActiveTexture(GL_TEXTURE1);
    gl->glBindTexture(GL_TEXTURE_2D, s.patch_lo[s.current]);
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, s.session.LayerTexture());
    Gpu::Uniforms& u = s.absorb;
    gl->glUniform1i(u.At("layer"), 0);
    gl->glUniform1i(u.At("previous_lo"), 1);
    gl->glUniform1i(u.At("previous_hi"), 2);
    gl->glUniform2i(u.At("patch_origin"), s.patch_x0, s.patch_y0);
    gl->glUniform1i(u.At("step_px"), s.patch_step);
    gl->glUniform1f(u.At("keep"), static_cast<float>(std::clamp(absorb.keep, kNone, kAll)));
    s.plain_ink = absorb.plain;
    gl->glUniform1i(u.At("plain_ink"), absorb.plain ? 1 : 0);
    s.SetMixSpace(u, absorb.mode);
    const MixVector load = EncodeMix(absorb.mode, absorb.load_color);
    gl->glUniform1f(u.At("load_amount"), static_cast<float>(std::clamp(absorb.load_amount, kNone, kAll)));
    gl->glUniform1f(u.At("load_alpha"), static_cast<float>(absorb.load_color.a) / Gpu::kChannelMax);
    gl->glUniform4f(u.At("load_lo"), load[0], load[1], load[2], load[3]);
    gl->glUniform2f(u.At("load_hi"), load[4], load[5]);
    // O patch lido aqui ainda deve a mistura dentro da ponta do carimbo anterior.
    s.BindTipMean(u, kAbsorbTipMeanUnit);
    s.session.GlContext()->DrawUnitQuad();
    s.current = next;
    // A mistura deste carimbo: soma agora a tinta sob a ponta; o puxão fica para quem ler o patch.
    s.tip_pull = 0;
    if (absorb.tip_mix > 0 && s.EnsureTipSum()) {
        s.SumTipInk(absorb.center, absorb.tip_radius);
        s.tip_pull = static_cast<float>(std::clamp(absorb.tip_mix, kNone, kAll));
    }
}

void GpuDabAccelerator::Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) {
    State& s = *state_;
    const BrushParams& params = *ctx.params;
    const bool blurs = params.mode == BrushPaintMode::Blur;
    // O Desfoque e os modos de pintura não têm patch: a conta deles só olha o destino.
    const bool uses_patch = !blurs && State::PaintModeOf(params) == 0;
    if (work.empty() || (uses_patch && s.patch_cells == 0) || !s.session.MakeCurrent()) {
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
    gl->glUseProgram(s.deposit_program);
    Gpu::Uniforms& u = s.deposit;
    const GLuint tip = params.custom_tip ? s.MaskTexture(*params.custom_tip) : 0;
    const GLuint grain = params.texture ? s.MaskTexture(*params.texture) : 0;
    const GLuint units[] = {destination, s.patch_lo[s.current], s.patch_hi[s.current], tip, grain};
    const char* const names[] = {"destination", "patch_lo", "patch_hi", "tip", "grain"};
    for (int unit = 4; unit >= 0; --unit) {
        gl->glActiveTexture(GL_TEXTURE0 + unit);
        gl->glBindTexture(GL_TEXTURE_2D, units[unit]);
        gl->glUniform1i(u.At(names[unit]), unit);
    }
    gl->glUniform4f(u.At("box"), static_cast<float>(box.x0), static_cast<float>(box.y0),
                    static_cast<float>(box.x1), static_cast<float>(box.y1));
    gl->glUniform2f(u.At("target"), static_cast<float>(s.session.Width()), static_cast<float>(s.session.Height()));
    gl->glUniform2i(u.At("destination_origin"), copied.x0, copied.y0);
    gl->glUniform1i(u.At("blur_mode"), blurs ? 1 : 0);
    gl->glUniform2i(u.At("sheet_size"), s.session.Width(), s.session.Height());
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
    gl->glUniform1i(u.At("plain_ink"), (s.plain_ink && uses_patch) ? 1 : 0);
    s.SetPaintInk(u, ctx);
    gl->glUniform1i(u.At("lock_alpha"), ctx.lock_alpha ? 1 : 0);
    const Gpu::Box& selected = s.selection.Bounds();
    gl->glUniform1i(u.At("selection_shape"), static_cast<int>(s.selection.Shape()));
    gl->glUniform4i(u.At("selection_bounds"), selected.x0, selected.y0, selected.x1, selected.y1);
    gl->glActiveTexture(GL_TEXTURE0 + kDepositSelectionUnit);
    gl->glBindTexture(GL_TEXTURE_2D, s.selection.Texture());
    gl->glUniform1i(u.At("selection_mask"), kDepositSelectionUnit);
    s.BindTipMean(u, kDepositTipMeanUnit);
    s.SetMixSpace(u, params.mix_mode);
    s.session.GlContext()->DrawUnitQuad();
    // Só depois de desenhar: os ladrilhos deste carimbo passam a estar atrasados na memória.
    for (const TileWorkItem& item : work) {
        s.session.MarkAhead(Gpu::TileRegion{item.tile, item.tx, item.ty, item.start_x, item.start_y, item.end_x,
                                            item.end_y});
    }
}

Color32 GpuDabAccelerator::ReadPixel(int32_t x, int32_t y) { return state_->session.ReadPixel(x, y); }

void GpuDabAccelerator::Flush() { state_->session.Flush(); }

bool GpuDabAccelerator::DefersTileWriteback() const noexcept { return state_->session.IsResident(); }

void GpuDabAccelerator::PrepareResident(const Layer* layer) noexcept { state_->resident_layer = layer; }

bool GpuDabAccelerator::IsResident() const noexcept { return state_->session.IsResident(); }

void GpuDabAccelerator::PaintResidentOver(QPainter& painter, const Canvas& canvas, const ViewState& view,
                                          QSize logical_size, const QRect& screen_rect) {
    State& s = *state_;
    if (!s.session.IsResident()) {
        return;
    }
    s.session.PaintResidentOver(painter, canvas, view, logical_size, screen_rect);
    s.ReportTextureBytes();
}

void GpuDabAccelerator::EndStroke() {
    State& s = *state_;
    s.session.End();
    if (s.session.MakeCurrent()) {
        // O patch pode ter centenas de MB e as máscaras são do pincel deste traço: saem agora.
        s.DropPatch();
        s.DropMasks();
    }
    s.ReportTextureBytes();
    // A camada e a cópia de trecho ficam para o traço seguinte, mas não para sempre
    // (ReleaseIdleMemory, gpu_dab_idle.cpp).
    s.idle_timer.start();
}

#else // sem OpenGL neste Qt: nenhum traço é aceito

bool GpuDabAccelerator::BeginStroke(const BrushParams&, const Canvas&, SparseGrid&) { return false; }
void GpuDabAccelerator::AbsorbMixPatch(const MixPatchAbsorb&) {}
void GpuDabAccelerator::Stamp(const DabContext&, const std::vector<TileWorkItem>&) {}
Color32 GpuDabAccelerator::ReadPixel(int32_t, int32_t) { return Color32::Transparent(); }
void GpuDabAccelerator::Flush() {}
void GpuDabAccelerator::EndStroke() {}
bool GpuDabAccelerator::DefersTileWriteback() const noexcept { return false; }
void GpuDabAccelerator::PrepareResident(const Layer*) noexcept {}
bool GpuDabAccelerator::IsResident() const noexcept { return false; }
void GpuDabAccelerator::PaintResidentOver(QPainter&, const Canvas&, const ViewState&, QSize, const QRect&) {}

#endif // QT_CONFIG(opengl)

} // namespace Draw
