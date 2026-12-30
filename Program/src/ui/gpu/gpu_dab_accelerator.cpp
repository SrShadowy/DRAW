#include "gpu_dab_accelerator.hpp"
#include "gpu_dab_state.hpp"
#include "../../core/canvas/canvas.hpp"
#include "gpu_status.hpp"
#include "../../core/base/crash_log.hpp"
#include "../../core/base/logger.hpp"
#include "../../tools/stroke_area.hpp"
#include "../common/ui_text.hpp"

#include <QCoreApplication>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace Draw {

void GpuDabAccelerator::SetEnabled(bool enabled) noexcept { Gpu::Settings::SetStampEnabled(enabled); }

bool GpuDabAccelerator::IsEnabled() noexcept { return Gpu::Settings::StampEnabled(); }

GpuDabAccelerator* GpuDabAccelerator::Shared() {
    // Sai junto com o QCoreApplication: o contexto de OpenGL não pode sobreviver à plataforma gráfica.
    static GpuDabAccelerator* shared = nullptr;
    if (!IsEnabled() || !QCoreApplication::instance()) {
        return nullptr;
    }
    if (!shared) {
#if QT_CONFIG(opengl)
        // As rotinas de saída rodam da última registrada para a primeira: o contexto, pedido antes,
        // ainda existe quando o acelerador sai (como na vista, canvas_gpu_state.cpp).
        (void)Gpu::Context::Shared();
#endif
        shared = new GpuDabAccelerator();
        qAddPostRoutine([]() {
            delete shared;
            shared = nullptr;
        });
    }
    return shared;
}

// O que os programas da placa fazem sem combinações: dedo simples/dedo com patch, desfoque,
// pincel que carrega tinta, tinta própria, mistura dentro da ponta, ponta customizada, textura,
// variação por carimbo, seleção, área do traço (F65, uma seleção por máscara) e transparência travada. Modos de pintura (Cor/Pincel/Aquarela/
// Marcador) são combinações com o espaço de mistura e ficam em AssessStroke, não nesta lista.
// Cada item tem prova no teste GpuDab.
DabFeatures GpuDabAccelerator::Capabilities() const noexcept {
    return DabFeature::ModeBlur | DabFeature::SmudgePlain | DabFeature::SmudgeMixPatch |
           DabFeature::MixPerceptual | DabFeature::MixPigment | DabFeature::PaintLoad | DabFeature::CarryInk |
           DabFeature::TipMix | DabFeature::CustomTip | DabFeature::Texture | DabFeature::DabVariation |
           DabFeature::Selection | DabFeature::ClosedArea | DabFeature::LockedAlpha;
}

// O motor/pincelada em segundo plano/HUD perguntam a mesma coisa: este traço vai pela placa agora?
// (Recursos, combinação de modo de pintura e limites de memória/textura/thread.)
void GpuDabAccelerator::StrokeDeclined(DabFeatures missing, std::string_view reason) {
    QString text;
    if (missing != 0) {
        const std::string name = reason.empty() ? std::string(FirstFeatureName(missing)) : std::string(reason);
        text = UiText::tr("fora do acelerador: %1").arg(UiText::FromEngine(name));
    } else if (!reason.empty()) {
        text = UiText::FromEngine(reason);
    } else {
        text = UiText::tr("processador");
    }
    Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, text);
}

#if QT_CONFIG(opengl)

namespace {

int64_t StrokeBoxSide(const BrushParams& params) noexcept {
    return static_cast<int64_t>(std::ceil(params.size * kTipDiagonal)) + kBoxSlackPx;
}

int64_t StrokeToolBytes(const BrushParams& params, int64_t selection_bytes) noexcept {
    const int64_t box = StrokeBoxSide(params);
    const int64_t patch_side = std::min<int64_t>(box, kSmudgePatchMaxCells);
    return box * box * Gpu::kBytesPerPixel + patch_side * patch_side * kPatchBytesPerCell + selection_bytes;
}

// Antes de o traço começar: a área (F65) ainda não existe, mas sempre será uma máscara.
int64_t ExpectedSelectionBytes(const BrushParams& params, const Canvas& canvas) noexcept {
    if (params.stay_in_area && HasStrokeAreaLines(canvas)) {
        return Gpu::SelectionMask::MaskBytes(canvas.Width(), canvas.Height());
    }
    return Gpu::SelectionMask::BytesFor(canvas.GetSelection(), canvas.Width(), canvas.Height());
}

} // namespace

StrokeAssessment GpuDabAccelerator::AssessStroke(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                                                 bool paints_mask, DabFeatures context) const {
    StrokeAssessment result;
    const State::Family family = State::FamilyOf(params);
    const bool paint_family = family == State::Family::PaintInk || family == State::Family::PaintMarker;
    DabFeatures needs = StrokeRequirements(params, canvas, layer, paints_mask, context);
    if (paint_family || UsesCarryInk(params)) {
        // Modos de pintura são combinações: os modos de pintura só valem fora do sRGB direto; o
        // pincel que carrega tinta vale nos três modos que aceita (UsesCarryInk), em qualquer mistura.
        needs &= ~(DabFeature::ModeColor | DabFeature::ModeBrush | DabFeature::ModeWaterColor | DabFeature::ModeMarker);
    }
    result.missing = needs & ~Capabilities();
    if (result.missing != 0) {
        result.reason = FirstFeatureName(result.missing);
        return result;
    }
    if (const char* why = State::PaintComboReason(params)) {
        result.reason = why;
        return result;
    }
    const int64_t box = StrokeBoxSide(params);
    const QString refusal = state_->session.Validate(canvas, StrokeToolBytes(params, ExpectedSelectionBytes(params, canvas)), box);
    if (!refusal.isEmpty()) {
        result.reason = refusal.toStdString();
    }
    return result;
}


// O traço fica no processador: registra o motivo e devolve false (o que BeginStroke devolve).
bool GpuDabAccelerator::Refuse(const QString& reason) {
    Gpu::Settings::SetStampStatus(Gpu::Backend::Cpu, reason);
    return false;
}

bool GpuDabAccelerator::BeginStroke(const BrushParams& params, const Canvas& canvas, const Selection& selection,
                                    SparseGrid& grid) {
    State& s = *state_;
    s.idle_timer.stop();   // voltou a pintar: o que estava guardado vai ser usado
    if (const char* why = State::PaintComboReason(params)) {
        return Refuse(QString::fromUtf8(why));
    }
    const int64_t box = StrokeBoxSide(params);
    const int64_t selection_bytes = Gpu::SelectionMask::BytesFor(selection, canvas.Width(), canvas.Height());
    const QString refusal = s.session.Begin(canvas, grid, StrokeToolBytes(params, selection_bytes), box);
    if (!refusal.isEmpty()) {
        return Refuse(refusal);
    }
    if (!s.EnsurePrograms()) {
        s.session.End();   // recusado depois de aberto: o motor não chama EndStroke
        return Refuse(UiText::tr("os programas da placa não compilaram (ver o log)"));
    }
    if (!s.selection.Prepare(*s.session.GlContext(), selection, canvas.Width(), canvas.Height())) {
        s.session.End();
        return Refuse(UiText::tr("a placa recusou a textura da seleção"));
    }
    if (!s.ReserveStroke(params, box)) {
        s.session.End();
        s.DropPatch();
        return Refuse(UiText::tr("a placa recusou a memória do traço"));
    }
    s.tip_pull = 0;
    // Para o log: lido aqui porque a camada residente solta o contexto, e sem ele a memória livre dá 0.
    const uint64_t budget_bytes = s.session.GlContext()->MemoryBudgetBytes();
    // A camada residente é pedida por traço e só vale se a placa também aceitar mostrá-la.
    const Layer* wanted = std::exchange(s.resident_layer, nullptr);
    const bool resident = wanted != nullptr && s.session.BeginResident(canvas, *wanted);
    s.ReportTextureBytes();
    Gpu::Settings::SetStampStatus(Gpu::Backend::OpenGl, resident ? UiText::tr("ativo, camada na placa")
                                                                 : UiText::tr("ativo"));
    RearmCrashLog();   // o driver pode ter carregado mais módulos desde o último traço
    // Se o driver encerrar o programa no meio do traço, isto é tudo o que sobra para entender a queda.
    LOG_DEBUG("GPU", "Traço na placa: folha {}x{}, pincel {:.0f} px{}, o DRAW segura {} MB de um teto de {} MB",
              canvas.Width(), canvas.Height(), params.size, resident ? ", camada na placa" : "",
              Gpu::Settings::TextureBytesInUse() / Gpu::kBytesPerMegabyte,
              budget_bytes / Gpu::kBytesPerMegabyte);
    return true;
}

Color32 GpuDabAccelerator::ReadPixel(int32_t x, int32_t y) { return state_->session.ReadPixel(x, y); }

void GpuDabAccelerator::Flush() { state_->session.Flush(); }

bool GpuDabAccelerator::DefersTileWriteback() const noexcept { return state_->session.IsResident(); }

void GpuDabAccelerator::PrepareResident(const Layer* layer) noexcept { state_->resident_layer = layer; }

bool GpuDabAccelerator::IsResident() const noexcept { return state_->session.IsResident(); }

size_t GpuDabAccelerator::TilesAway() const noexcept { return state_->session.TilesAway(); }

bool GpuDabAccelerator::IsTileHome(int32_t tx, int32_t ty) const noexcept { return state_->session.IsTileHome(tx, ty); }

size_t GpuDabAccelerator::LandStep() { return state_->session.LandStep(); }

void GpuDabAccelerator::PaintResidentOver(QPainter& painter, const Canvas& canvas, const ViewState& view,
                                          QSize logical_size, const QRect& screen_rect) {
    State& s = *state_;
    if (!s.session.IsResident()) {
        return;
    }
    s.session.PaintResidentOver(painter, canvas, view, logical_size, screen_rect);
    s.ReportTextureBytes();
}

void GpuDabAccelerator::PaintResidentOnSurface(const Gpu::SurfaceTarget& surface, const Canvas& canvas,
                                               const ViewState& view, QSize logical_size,
                                               double device_pixel_ratio, const QRect& screen_rect) {
    State& s = *state_;
    if (!s.session.IsResident()) {
        return;
    }
    s.session.PaintResidentOnSurface(surface, canvas, view, logical_size, device_pixel_ratio, screen_rect);
    s.queue.CloseBlock();
    s.ReportTextureBytes();
}

void GpuDabAccelerator::EndStroke() {
    State& s = *state_;
    s.session.End();
    if (s.session.MakeCurrent()) {
        // O patch pode ter centenas de MB e as máscaras são do pincel deste traço: saem agora.
        s.DropPatch();
        s.DropMasks();
        s.queue.Clear(s.session.Gl());
    }
    s.ReportTextureBytes();
    // A camada e a cópia de trecho ficam para o traço seguinte, mas não para sempre
    // (ReleaseIdleMemory, gpu_dab_idle.cpp).
    s.idle_timer.start();
}

#else // sem OpenGL neste Qt: nenhum traço é aceito

StrokeAssessment GpuDabAccelerator::AssessStroke(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                                                 bool paints_mask, DabFeatures context) const {
    return DabAccelerator::AssessStroke(params, canvas, layer, paints_mask, context);
}
bool GpuDabAccelerator::BeginStroke(const BrushParams&, const Canvas&, const Selection&, SparseGrid&) { return false; }
Color32 GpuDabAccelerator::ReadPixel(int32_t, int32_t) { return Color32::Transparent(); }
void GpuDabAccelerator::Flush() {}
void GpuDabAccelerator::EndStroke() {}
bool GpuDabAccelerator::DefersTileWriteback() const noexcept { return false; }
void GpuDabAccelerator::PrepareResident(const Layer*) noexcept {}
bool GpuDabAccelerator::IsResident() const noexcept { return false; }
size_t GpuDabAccelerator::TilesAway() const noexcept { return 0; }
bool GpuDabAccelerator::IsTileHome(int32_t, int32_t) const noexcept { return true; }
size_t GpuDabAccelerator::LandStep() { return 0; }
void GpuDabAccelerator::PaintResidentOver(QPainter&, const Canvas&, const ViewState&, QSize, const QRect&) {}
void GpuDabAccelerator::PaintResidentOnSurface(const Gpu::SurfaceTarget&, const Canvas&, const ViewState&, QSize,
                                               double, const QRect&) {}

#endif // QT_CONFIG(opengl)

} // namespace Draw
