#include "reference_detail.hpp"

#include "../../core/canvas/canvas.hpp"
#include "../canvas/canvas_display_filter.hpp"
#include "../canvas/canvas_stroke_handler.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/stroke_icon.hpp"
#include "../common/ui_text.hpp"
#include "../dialogs/reference_dock.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QLabel>
#include <QPainter>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

constexpr int kRefreshMs = 30;
constexpr double kWheelZoom = 1.15;
constexpr int kHalfGapPx = 4;
constexpr int kMarginPx = 6;
constexpr int kCaptionAlpha = 215;
constexpr int kIconPx = 18;
constexpr int kButtonPx = 30;
constexpr int kSliderPx = 90;
constexpr int kZoomTextPx = 40;
constexpr int kSliderStep = 10;           // décimos de zoom
constexpr double kCrossNear = 4;          // a mira deixa o ponto do meio à vista
constexpr double kCrossFar = 11;
constexpr char kCloseStroke[] = "M6 6l12 12M18 6L6 18";

QString DetailStyle() {
    const ThemePalette& c = Theme::Active().colors;
    return QStringLiteral("#referenceDetail { background: transparent; border: none; }"
                          "#detailHeader { background: transparent; border: none; }"
                          "#detailHeader QLabel { background: transparent; color: %1; font-weight: 600; }"
                          "#detailHeader QToolButton { background: transparent; border: none; border-radius: 8px; }"
                          "#detailHeader QToolButton:hover { background: %2; }")
        .arg(c.text.primary, c.surface.control_hover);
}

void PaintCross(QPainter& painter, const QPointF& at) {
    painter.setRenderHint(QPainter::Antialiasing);
    for (const QPen& pen : {QPen(QColor(0, 0, 0, 150), 4, Qt::SolidLine, Qt::RoundCap), QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap)}) {
        painter.setPen(pen);
        for (const QPointF& way : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)}) {
            painter.drawLine(at + way * kCrossNear, at + way * kCrossFar);
        }
    }
}

void PaintCaption(QPainter& painter, const QRect& area, const QString& text) {
    const QSize size = painter.fontMetrics().size(Qt::TextSingleLine, text) + QSize(2 * kMarginPx, kMarginPx);
    const QRect box(area.left() + kMarginPx, area.bottom() - kMarginPx - size.height(), size.width(), size.height());
    QColor back(Theme::Active().colors.surface.window);
    back.setAlpha(kCaptionAlpha);
    painter.setPen(Qt::NoPen);
    painter.setBrush(back);
    painter.drawRoundedRect(box, kMarginPx, kMarginPx);
    painter.setPen(QColor(Theme::Active().colors.text.primary));
    painter.drawText(box, Qt::AlignCenter, text);
}

} // namespace

ReferenceDetail::ReferenceDetail(QWidget* parent, CanvasWidget& canvas) : QWidget(parent) {
    setObjectName(QStringLiteral("referenceDetail"));
    setWindowTitle(UiText::tr("Detalhe"));
    setWindowFlag(Qt::Window, true);
    header_ = new QWidget(this);
    header_->setObjectName(QStringLiteral("detailHeader"));
    title_ = new QLabel(header_);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // nome comprido não alarga o painel
    auto* zoom = new QSlider(Qt::Horizontal, header_);
    zoom->setObjectName(QStringLiteral("detailZoom"));
    zoom->setRange(static_cast<int>(ReferenceDetailView::kMinZoom * kSliderStep),
                   static_cast<int>(ReferenceDetailView::kMaxZoom * kSliderStep));
    zoom->setFixedWidth(kSliderPx);
    zoom->setFocusPolicy(Qt::NoFocus);
    zoom->setToolTip(UiText::tr("Aproximação do detalhe"));
    zoom->setAccessibleName(zoom->toolTip());
    auto* zoom_text = new QLabel(header_);
    zoom_text->setFixedWidth(kZoomTextPx);
    auto* close = new QToolButton(header_);
    close->setIcon(ThemedStrokeIcon(QLatin1String(kCloseStroke)));
    close->setIconSize(QSize(kIconPx, kIconPx));
    close->setFixedSize(kButtonPx, kButtonPx);
    close->setFocusPolicy(Qt::NoFocus);
    close->setToolTip(UiText::tr("Fechar o detalhe"));
    connect(close, &QToolButton::clicked, this, &ReferenceDetail::closed);
    auto* row = new QHBoxLayout(header_);
    row->setContentsMargins(kMarginPx, 0, 0, 0);
    row->addWidget(title_, 1);
    row->addWidget(zoom);
    row->addWidget(zoom_text);
    row->addWidget(close);
    view_ = new ReferenceDetailView(this, canvas);
    const auto show_zoom = [this, zoom, zoom_text]() {
        const QSignalBlocker quiet(zoom);
        zoom->setValue(static_cast<int>(std::lround(view_->Zoom() * kSliderStep)));
        zoom_text->setText(QStringLiteral("%1×").arg(view_->Zoom(), 0, 'f', 1));
    };
    connect(view_, &ReferenceDetailView::zoomChanged, this, show_zoom);
    connect(zoom, &QSlider::valueChanged, view_, [this](int value) { view_->SetZoom(static_cast<double>(value) / kSliderStep); });
    show_zoom();
    SetName(QString());
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(kMarginPx, kMarginPx, kMarginPx, kMarginPx);
    column->setSpacing(kMarginPx);
    column->addWidget(header_);
    column->addWidget(view_, 1);
    LiveTheme::Style(*this, &DetailStyle);
    LiveTheme::OnChange(*this, [this]() { update(); });
}

void ReferenceDetail::Point(const ReferenceItem& item, const QPointF& uv) {
    if (isVisible()) {
        SetName(item.name);
        view_->Point(item, uv);
    }
}

void ReferenceDetail::SetName(const QString& name) {
    title_->setText(name.isEmpty() ? UiText::tr("Detalhe") : UiText::tr("Detalhe") + QStringLiteral(" · ") + name);
    title_->setToolTip(name.toHtmlEscaped());
}

void ReferenceDetail::paintEvent(QPaintEvent*) {
    PaintDockFrame(*this);
}

ReferenceDetailView::ReferenceDetailView(QWidget* parent, CanvasWidget& canvas)
    : QWidget(parent), canvas_(&canvas) {
    setObjectName(QStringLiteral("detailView"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    refresh_.setSingleShot(true);
    refresh_.setInterval(kRefreshMs);
    connect(&refresh_, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    connect(&canvas, &CanvasWidget::strokeFinished, &refresh_, qOverload<>(&QTimer::start));
    connect(&canvas, &CanvasWidget::historyChanged, &refresh_, qOverload<>(&QTimer::start));
    connect(&canvas, &CanvasWidget::viewportChanged, &refresh_, [this]() {
        const bool on = canvas_ && canvas_->IsTonesView();
        if (std::exchange(tones_, on) != on) {
            update();
        }
    });
}

void ReferenceDetailView::Point(const ReferenceItem& item, const QPointF& uv) {
    item_ = item;
    item_.inner_zoom = 1;   // aqui o zoom é o do detalhe
    uv_ = item.inner_at + uv / item.inner_zoom;
    has_item_ = true;
    if (!refresh_.isActive()) {
        refresh_.start();
    }
}

void ReferenceDetailView::SetZoom(double zoom) {
    zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
    emit zoomChanged();
    update();
}

void ReferenceDetailView::wheelEvent(QWheelEvent* event) {
    SetZoom(zoom_ * (event->angleDelta().y() > 0 ? kWheelZoom : 1 / kWheelZoom));
    event->accept();
}

void ReferenceDetailView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(Theme::Active().colors.surface.deep));
    if (!has_item_) {
        painter.setPen(QColor(Theme::Active().colors.text.secondary));
        painter.drawText(rect().adjusted(kMarginPx, 0, -kMarginPx, 0), Qt::AlignCenter | Qt::TextWordWrap,
                         UiText::tr("Passe a caneta numa referência. Se ela estiver ligada ao desenho, "
                                    "o mesmo ponto dele aparece ao lado."));
        return;
    }
    if (!item_.IsLinked()) {
        PaintReferenceSide(painter, rect());
        return;
    }
    const int half = width() / 2 - kHalfGapPx / 2;
    PaintReferenceSide(painter, QRect(0, 0, half, height()));
    PaintDrawingSide(painter, QRect(width() - half, 0, half, height()));
}

void ReferenceDetailView::PaintReferenceSide(QPainter& painter, const QRect& area) const {
    ReferenceItem close = item_;
    close.rotation_deg = 0;
    close.scale = item_.IsLinked() ? item_.link.width() * zoom_ / item_.Size().width() : zoom_;
    close.center = QPointF();
    const QPointF middle = QRectF(area).center();
    close.center = middle - ReferencePointAt(close, uv_);
    painter.save();
    painter.setClipRect(area);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    PaintToned(painter, area, tones_, [&close](QPainter& into) { PaintReference(into, close); });
    PaintCross(painter, middle);
    PaintCaption(painter, area, UiText::tr("Referência"));
    painter.restore();
}

// Lido pixel a pixel do desenho, só o pedaço que aparece. Com um traço aberto, fica o de antes.
void ReferenceDetailView::PaintDrawingSide(QPainter& painter, const QRect& area) const {
    if (!canvas_ || !canvas_->GetCanvas() || CanvasStrokeHandler::StrokeOpen(*canvas_)) {
        return;
    }
    const Canvas& canvas = *canvas_->GetCanvas();
    const QPointF at = item_.link.topLeft() + QPointF(uv_.x() * item_.link.width(), uv_.y() * item_.link.height());
    const QSizeF seen = QSizeF(area.size()) / zoom_;
    const int left = static_cast<int>(std::floor(at.x() - seen.width() / 2));
    const int top = static_cast<int>(std::floor(at.y() - seen.height() / 2));
    QImage piece(static_cast<int>(std::ceil(seen.width())) + 1, static_cast<int>(std::ceil(seen.height())) + 1,
                 QImage::Format_ARGB32);
    piece.fill(Qt::transparent);
    const QRect sheet = QRect(0, 0, canvas.Width(), canvas.Height()).intersected(QRect(QPoint(left, top), piece.size()));
    for (int y = sheet.top(); y <= sheet.bottom(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(piece.scanLine(y - top));
        for (int x = sheet.left(); x <= sheet.right(); ++x) {
            const Color32 color = canvas.SampleCompositedPixel(x, y);
            row[x - left] = qRgba(color.r, color.g, color.b, color.a);
        }
    }
    const QPointF middle = QRectF(area).center();
    painter.save();
    painter.setClipRect(area);
    painter.drawImage(QRectF(middle + (QPointF(left, top) - at) * zoom_, QSizeF(piece.size()) * zoom_), tones_ ? ToneImage(piece) : piece);
    PaintCross(painter, middle);
    PaintCaption(painter, area, UiText::tr("Seu desenho"));
    painter.restore();
}

} // namespace Draw
