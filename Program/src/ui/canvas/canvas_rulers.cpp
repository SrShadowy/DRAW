#include "canvas_rulers.hpp"
#include "canvas_input_filter.hpp"
#include "canvas_sheet_guide_handler.hpp"
#include "canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include <QEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kMinLabelGapPx = 60;   // entre dois números, na tela
constexpr double kMinLabelStep = 1;      // px do canvas: número quebrado na régua não ajuda
constexpr int kTicksPerLabel = 10;
constexpr int kHalfTick = 5;
constexpr double kMinTickGapPx = 5;     // mais juntos que isto, só os do meio e os numerados
constexpr int kSmallTickPx = 4;
constexpr int kHalfTickPx = 7;
constexpr int kLabelFontPx = 9;
constexpr int kLabelPaddingPx = 2;
constexpr int kMarkerRepaintPx = 2;     // em volta do marcador do ponteiro
constexpr size_t kTop = 0;
constexpr size_t kLeft = 1;

} // namespace

// Uma das duas faixas. A de cima começa no canto, por isso o zero da vista fica em kRulerThicknessPx nela.
class CanvasRulerStrip : public QWidget {
public:
    CanvasRulerStrip(CanvasWidget& canvas, Qt::Orientation side) : canvas_(canvas), side_(side) {
        setObjectName(side == Qt::Horizontal ? "canvasRulerTop" : "canvasRulerLeft");
        setCursor(side == Qt::Horizontal ? Qt::SplitVCursor : Qt::SplitHCursor);
        setToolTip(UiText::tr("Arraste daqui para dentro do canvas para criar uma linha-guia. "
                              "Para apagar, arraste a guia de volta com a ferramenta Mover ou Régua. O botão direito na guia a transforma em régua."));
    }

    void SetPointer(std::optional<QPointF> view_pos) {
        const std::optional<int> next =
            view_pos ? std::optional<int>(static_cast<int>(std::lround(Along(*view_pos))) + Offset()) : std::nullopt;
        if (next == pointer_) {
            return;
        }
        UpdateMarker();
        pointer_ = next;
        UpdateMarker();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        const ThemePalette& colors = Theme::Active().colors;
        QPainter painter(this);
        painter.fillRect(event->rect(), ThemeColors::ToQColor(colors.surface.panel));
        QFont font = painter.font();
        font.setPixelSize(kLabelFontPx);
        painter.setFont(font);
        if (canvas_.GetCanvas()) {
            DrawTicks(painter, event->rect(), ThemeColors::ToQColor(colors.text.secondary));
        }
        painter.setPen(ThemeColors::ToQColor(colors.border.standard));
        DrawAcross(painter, 0, Length(), kRulerThicknessPx - 1);
        if (pointer_) {
            painter.setPen(ThemeColors::ToQColor(colors.brand.primary));
            DrawTick(painter, *pointer_, kRulerThicknessPx);
        }
    }

    void mousePressEvent(QMouseEvent* event) override {
        event->accept();
        if (event->button() == Qt::LeftButton && !ShouldIgnoreMouse(*event, tablet_seen_)) {
            Pull(event->position());
        }
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        event->accept();
        if (pulling_ && !ShouldIgnoreMouse(*event, tablet_seen_)) {
            Drag(event->position());
        }
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        event->accept();
        if (event->button() == Qt::LeftButton && !ShouldIgnoreMouse(*event, tablet_seen_)) {
            Drop(event->position());
        }
    }
    void tabletEvent(QTabletEvent* event) override {
        event->accept();
        tablet_seen_ = true;
        if (event->type() == QEvent::TabletPress && event->button() == Qt::LeftButton) {
            Pull(event->position());
        } else if (event->type() == QEvent::TabletMove && pulling_) {
            Drag(event->position());
        } else if (event->type() == QEvent::TabletRelease) {
            Drop(event->position());
        }
    }

private:
    [[nodiscard]] bool Top() const noexcept { return side_ == Qt::Horizontal; }
    [[nodiscard]] int Offset() const noexcept { return Top() ? kRulerThicknessPx : 0; }
    [[nodiscard]] int Length() const { return Top() ? width() : height(); }
    [[nodiscard]] double Along(QPointF p) const noexcept { return Top() ? p.x() : p.y(); }

    void UpdateMarker() {
        if (!pointer_) {
            return;
        }
        const int from = *pointer_ - kMarkerRepaintPx;
        const int size = 2 * kMarkerRepaintPx + 1;
        update(Top() ? QRect(from, 0, size, height()) : QRect(0, from, width(), size));
    }

    // Traço de `length` px, da borda do canvas para fora.
    void DrawTick(QPainter& painter, int at, int length) const {
        const int edge = kRulerThicknessPx - 1;
        if (Top()) {
            painter.drawLine(at, edge - length + 1, at, edge);
        } else {
            painter.drawLine(edge - length + 1, at, edge, at);
        }
    }
    void DrawAcross(QPainter& painter, int from, int to, int at) const {
        if (Top()) {
            painter.drawLine(from, at, to, at);
        } else {
            painter.drawLine(at, from, at, to);
        }
    }
    void DrawLabel(QPainter& painter, int at, const QString& text) const {
        const int ascent = painter.fontMetrics().ascent();
        if (Top()) {
            painter.drawText(at + kLabelPaddingPx, ascent, text);
            return;
        }
        painter.save();   // na da esquerda, o número sobe pela faixa
        painter.translate(ascent, at - kLabelPaddingPx);
        painter.rotate(-90);
        painter.drawText(0, 0, text);
        painter.restore();
    }

    void DrawTicks(QPainter& painter, const QRect& dirty, const QColor& color) const {
        const RulerScale scale = RulerScaleOf(canvas_, side_);
        if (scale.per_px == 0) {
            return;
        }
        const double label_step = RulerLabelStep(std::abs(scale.per_px));
        const double tick_step = label_step / kTicksPerLabel;
        const double tick_gap_px = tick_step / std::abs(scale.per_px);
        const int stride = tick_gap_px >= kMinTickGapPx ? 1 : kHalfTick;
        // Um número à frente: o texto dele pode começar fora da área suja e entrar nela.
        const double margin = label_step / std::abs(scale.per_px);
        const double from_px = (Top() ? dirty.left() : dirty.top()) - Offset() - margin;
        const double to_px = (Top() ? dirty.right() : dirty.bottom()) - Offset() + margin;
        const double a = scale.start + from_px * scale.per_px;
        const double b = scale.start + to_px * scale.per_px;
        const auto first = static_cast<long long>(std::floor(std::min(a, b) / label_step)) * kTicksPerLabel;
        const auto last = static_cast<long long>(std::ceil(std::max(a, b) / tick_step));

        painter.setPen(color);
        for (long long i = first; i <= last; i += stride) {
            const double value = static_cast<double>(i) * tick_step;
            const int at = static_cast<int>(std::lround((value - scale.start) / scale.per_px)) + Offset();
            if (i % kTicksPerLabel == 0) {
                DrawTick(painter, at, kRulerThicknessPx);
                DrawLabel(painter, at, QString::number(value));
            } else {
                DrawTick(painter, at, i % kHalfTick == 0 ? kHalfTickPx : kSmallTickPx);
            }
        }
        if (Top()) {   // o canto não é régua
            painter.fillRect(QRect(0, 0, kRulerThicknessPx, kRulerThicknessPx),
                             ThemeColors::ToQColor(Theme::Active().colors.surface.panel));
        }
    }

    [[nodiscard]] QPointF ToCanvasView(QPointF pos) const { return pos + QPointF(this->pos() - canvas_.pos()); }

    void Pull(QPointF pos) {
        if (pulling_ || !canvas_.GetCanvas()) {
            return;
        }
        pulling_ = true;
        // A guia corre ao longo da régua: fica presa ao eixo que ela NÃO mostra.
        const SheetAxis axis = RulerScaleOf(canvas_, side_).shows_x ? SheetAxis::Horizontal : SheetAxis::Vertical;
        CanvasSheetGuideHandler::BeginPull(canvas_, axis);
        CanvasSheetGuideHandler::DragTo(canvas_, ToCanvasView(pos));
    }
    void Drag(QPointF pos) { CanvasSheetGuideHandler::DragTo(canvas_, ToCanvasView(pos)); }
    void Drop(QPointF pos) {
        if (!pulling_) {
            return;
        }
        pulling_ = false;
        Drag(pos);
        CanvasSheetGuideHandler::EndDrag(canvas_);
    }

    CanvasWidget& canvas_;
    Qt::Orientation side_;
    std::optional<int> pointer_;
    bool pulling_ = false;
    bool tablet_seen_ = false;
};

RulerScale RulerScaleOf(const CanvasWidget& canvas, Qt::Orientation side) {
    const Vec2 start = canvas.MapScreenToCanvas(QPointF(0, 0));
    const Vec2 step = canvas.MapScreenToCanvas(side == Qt::Horizontal ? QPointF(1, 0) : QPointF(0, 1)) - start;
    const bool shows_x = side == Qt::Horizontal ? std::abs(step.x) >= std::abs(step.y)
                                                : std::abs(step.x) > std::abs(step.y);
    return shows_x ? RulerScale{true, start.x, step.x} : RulerScale{false, start.y, step.y};
}

double RulerLabelStep(double canvas_px_per_screen_px) noexcept {
    const double wanted = std::max(canvas_px_per_screen_px * kMinLabelGapPx, kMinLabelStep);
    const double decade = std::pow(10, std::floor(std::log10(wanted)));
    for (const int factor : {1, 2, 5}) {
        if (factor * decade >= wanted) {
            return factor * decade;
        }
    }
    return 10 * decade;
}

CanvasRulers::CanvasRulers(CanvasWidget& canvas) : QObject(&canvas), canvas_(canvas) {
    strips_[kTop] = new CanvasRulerStrip(canvas, Qt::Horizontal);
    strips_[kLeft] = new CanvasRulerStrip(canvas, Qt::Vertical);
    connect(&canvas, &CanvasWidget::viewportChanged, this, &CanvasRulers::Repaint);
    connect(&canvas, &CanvasWidget::canvasCropped, this, &CanvasRulers::Repaint);
    connect(&canvas, &CanvasWidget::sheetGuidesChanged, this, &CanvasRulers::Repaint);
    canvas.installEventFilter(this);
    FollowHost();
}

CanvasRulers::~CanvasRulers() {
    for (const QPointer<CanvasRulerStrip>& strip : strips_) {
        delete strip.data();
    }
}

void CanvasRulers::SetShown(bool on) {
    if (shown_ != on) {
        shown_ = on;
        PlaceStrips();
    }
}

QWidget* CanvasRulers::Strip(Qt::Orientation side) const {
    return strips_[side == Qt::Horizontal ? kTop : kLeft];
}

void CanvasRulers::FollowHost() {
    SetHostMargins(0);
    host_ = canvas_.parentWidget();
    for (const QPointer<CanvasRulerStrip>& strip : strips_) {
        if (strip) {
            strip->hide();
            strip->setParent(host_);
        }
    }
    PlaceStrips();
}

void CanvasRulers::SetHostMargins(int thickness) {
    if (host_ && host_->layout()) {
        host_->layout()->setContentsMargins(thickness, thickness, 0, 0);
    }
}

void CanvasRulers::PlaceStrips() {
    const bool on = shown_ && host_ && !canvas_.isHidden();
    SetHostMargins(on ? kRulerThicknessPx : 0);
    for (const QPointer<CanvasRulerStrip>& strip : strips_) {
        if (strip) {
            strip->setVisible(on);
        }
    }
    if (!on || !strips_[kTop] || !strips_[kLeft]) {
        return;
    }
    const QRect area = canvas_.geometry();
    strips_[kTop]->setGeometry(area.x() - kRulerThicknessPx, area.y() - kRulerThicknessPx,
                               area.width() + kRulerThicknessPx, kRulerThicknessPx);
    strips_[kLeft]->setGeometry(area.x() - kRulerThicknessPx, area.y(), kRulerThicknessPx, area.height());
}

void CanvasRulers::Repaint() {
    for (const QPointer<CanvasRulerStrip>& strip : strips_) {
        if (strip && shown_) {
            strip->update();
        }
    }
}

void CanvasRulers::PointerAt(std::optional<QPointF> view_pos) {
    for (const QPointer<CanvasRulerStrip>& strip : strips_) {
        if (strip && shown_) {
            strip->SetPointer(view_pos);
        }
    }
}

bool CanvasRulers::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &canvas_) {
        switch (event->type()) {
            case QEvent::ParentChange:
                FollowHost();
                break;
            case QEvent::Move:
            case QEvent::Resize:
            case QEvent::ShowToParent:
            case QEvent::HideToParent:
                PlaceStrips();
                break;
            case QEvent::MouseMove:
                PointerAt(static_cast<QMouseEvent*>(event)->position());
                break;
            case QEvent::TabletMove:
                PointerAt(static_cast<QTabletEvent*>(event)->position());
                break;
            case QEvent::Leave:
                PointerAt(std::nullopt);
                break;
            default:
                break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace Draw
