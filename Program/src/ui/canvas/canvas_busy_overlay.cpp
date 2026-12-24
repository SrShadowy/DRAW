#include "canvas_busy_overlay.hpp"
#include "../common/ui_text.hpp"
#include <QPainter>
#include <QPaintEvent>
#include <QFontMetrics>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kOverlayHeight = 32;
constexpr int kOverlayMinWidth = 136;
constexpr int kTextLeft = 34;
constexpr int kTextRightPad = 16;
constexpr int kTextPixelSize = 12;
constexpr int kPercentMax = 100;
constexpr int kFullCircleSixteenths = 360 * 16;
constexpr int kQuarterTurnSixteenths = 90 * 16;
constexpr int kStatusDotDiameter = 7;
constexpr qreal kArcPenWidth = 2.2;

QColor AccentColorFor(BusyTone tone) noexcept {
    switch (tone) {
        case BusyTone::Info:
            return QColor(56, 159, 255);
        case BusyTone::Warning:
            return QColor(245, 166, 35);
        case BusyTone::Error:
            return QColor(239, 83, 80);
    }
    return QColor(56, 159, 255);
}

QColor BorderColorFor(BusyTone tone) noexcept {
    switch (tone) {
        case BusyTone::Info:
            return QColor(255, 255, 255, 38);
        case BusyTone::Warning:
            return QColor(245, 166, 35, 120);
        case BusyTone::Error:
            return QColor(239, 83, 80, 140);
    }
    return QColor(255, 255, 255, 38);
}

} // namespace

CanvasBusyOverlay::CanvasBusyOverlay(QWidget* parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setFixedHeight(kOverlayHeight);
    setFixedWidth(kOverlayMinWidth);
    hide();

    connect(&timer_, &QTimer::timeout, this, [this]() {
        angle_deg_ = (angle_deg_ + 8) % 360;
        update();
    });
    auto_hide_timer_.setSingleShot(true);
    connect(&auto_hide_timer_, &QTimer::timeout, this, &CanvasBusyOverlay::HideBusy);
}

void CanvasBusyOverlay::ApplyPresentation(const QString& text, BusyTone tone, bool animate_spinner,
                                          int progress_percent, int auto_hide_ms,
                                          BusySource source) {
    text_ = text.isEmpty() ? UiText::tr("Aplicando...") : text;
    tone_ = tone;
    animate_spinner_ = animate_spinner;
    progress_percent_ = progress_percent;
    source_ = source;
    is_busy_ = true;

    auto_hide_timer_.stop();
    if (auto_hide_ms > 0) {
        auto_hide_timer_.start(auto_hide_ms);
    }

    // A capsula cresce para caber o texto: notificacoes longas ("Salvando automaticamente...",
    // progresso com tamanho em MB) nao caberiam nos 136 px originais.
    // Mesma fonte do paintEvent (Medium e mais larga que Normal): medir com a fonte errada
    // cortaria o ultimo caractere da notificacao.
    QFont measured = font();
    measured.setPixelSize(kTextPixelSize);
    measured.setWeight(QFont::Medium);
    const int text_width = QFontMetrics(measured).horizontalAdvance(text_);
    setFixedWidth(std::max(kOverlayMinWidth, kTextLeft + text_width + kTextRightPad));
    if (parentWidget()) {
        UpdatePosition(parentWidget()->width(), parentWidget()->height());
    }
    show();
    raise();
    if (animate_spinner_) {
        if (!timer_.isActive()) {
            timer_.start(16); // ~60 FPS
        }
    } else {
        timer_.stop();
    }
    update();
}

void CanvasBusyOverlay::ShowBusy(const QString& text, BusySource source) {
    ApplyPresentation(text, BusyTone::Info, true, -1, 0, source);
}

void CanvasBusyOverlay::ShowProgress(const QString& text, int percent,
                                     BusyTone tone, BusySource source) {
    const int clamped = std::clamp(percent, 0, kPercentMax);
    ApplyPresentation(text, tone, false, clamped, 0, source);
}

void CanvasBusyOverlay::ShowNotice(const QString& text, BusyTone tone,
                                   int auto_hide_ms, BusySource source) {
    ApplyPresentation(text, tone, false, -1, auto_hide_ms, source);
}

void CanvasBusyOverlay::HideBusy() {
    is_busy_ = false;
    progress_percent_ = -1;
    source_ = BusySource::General;
    timer_.stop();
    auto_hide_timer_.stop();
    hide();
}

void CanvasBusyOverlay::HideBusyFor(BusySource source) {
    if (is_busy_ && source_ == source) {
        HideBusy();
    }
}

void CanvasBusyOverlay::UpdatePosition(int parent_width, int parent_height) {
    Q_UNUSED(parent_height);
    // Canto superior direito com margens de 16px
    int x = parent_width - width() - 16;
    int y = 16;
    move(std::max(0, x), y);
}

void CanvasBusyOverlay::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Fundo translúcido elegante estilo cápsula
    QRectF bg_rect(0.5, 0.5, width() - 1.0, height() - 1.0);
    p.setPen(QPen(BorderColorFor(tone_), 1.0));
    p.setBrush(QColor(22, 24, 28, 220));
    p.drawRoundedRect(bg_rect, 15.0, 15.0);

    // Indicador visual à esquerda (spinner, arco de progresso ou ponto de status)
    const qreal center_x = 18.0;
    const qreal center_y = height() * 0.5;
    const qreal radius = 6.5;
    const QRectF spinner_rect(center_x - radius, center_y - radius, radius * 2.0, radius * 2.0);
    const QColor accent = AccentColorFor(tone_);

    // Trilho de fundo
    p.setPen(QPen(QColor(255, 255, 255, 30), 2.0, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(spinner_rect);

    if (progress_percent_ >= 0) {
        const int span = -(progress_percent_ * kFullCircleSixteenths) / kPercentMax;
        p.setPen(QPen(accent, kArcPenWidth, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(spinner_rect, kQuarterTurnSixteenths, span);
    } else if (animate_spinner_) {
        // Arco em rotação contínua
        p.setPen(QPen(accent, kArcPenWidth, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(spinner_rect, -angle_deg_ * 16, -100 * 16);
    } else {
        // Ponto colorido para alertas/confirmações
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        const int half_dot = kStatusDotDiameter / 2;
        p.drawEllipse(QRect(static_cast<int>(center_x) - half_dot,
                            static_cast<int>(center_y) - half_dot,
                            kStatusDotDiameter, kStatusDotDiameter));
    }

    // Texto de feedback ("Aplicando...")
    p.setPen(QColor(240, 240, 245));
    QFont font = p.font();
    font.setPixelSize(12);
    font.setWeight(QFont::Medium);
    p.setFont(font);

    QRect text_rect(kTextLeft, 0, width() - kTextLeft - kTextRightPad, height());
    p.drawText(text_rect, Qt::AlignVCenter | Qt::AlignLeft, text_);
}

} // namespace Draw
