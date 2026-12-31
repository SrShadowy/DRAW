#include "radial_menu.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QAction>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numbers>

namespace Draw {

namespace {

constexpr int kInnerRadiusPx = 34;
constexpr int kOuterRadiusPx = 104;
constexpr int kDeadRadiusPx = 20;     // o centro: soltar aqui fecha sem fazer nada
constexpr int kReachPx = 50;          // quanto se pode passar do arco e ainda valer a fatia
constexpr double kSliceGapPx = 2.0;   // vão entre fatias, igual do começo ao fim do raio
constexpr int kIconPx = 24;
constexpr int kLabelGapPx = 8;
constexpr int kLabelPadHPx = 10;
constexpr int kLabelHeightPx = 28;
constexpr double kLabelCenteredBelow = 0.3;   // seno ou cosseno: até uns 17° do meio do lado
constexpr int kEdgePx = 2;            // folga para a borda não ser cortada
constexpr int kHalfTurnDeg = 180;
constexpr int kQuarterTurnDeg = 90;
constexpr int kUpDeg = 270;
// Na ordem de preferência; a diagonal só ganha quando nenhum dos quatro lados cabe.
constexpr int kFacings[] = {0, 180, 270, 90, 225, 315, 135, 45};
// Um nome de fatia que passaria da janela pesa como afastar o centro isto do cursor.
constexpr double kLabelPenaltyPx = 30.0;

double Radians(int degrees) {
    return degrees * std::numbers::pi / kHalfTurnDeg;
}

// Quanto o meio círculo virado para `facing` ocupa, a partir do centro, na direção `side`.
double Extent(int facing, int side) {
    const int turn = std::abs(facing - side) % (2 * kHalfTurnDeg);
    const int between = std::min(turn, 2 * kHalfTurnDeg - turn);
    const double reach = between <= kQuarterTurnDeg ? 1.0 : std::cos(Radians(between - kQuarterTurnDeg));
    return kOuterRadiusPx * reach + kEdgePx;
}

// Centro mais perto de `center` com o meio círculo dentro da área; onde a área não comporta, fica.
QPointF CenterInside(const QPointF& center, int facing, const QRectF& area) {
    const double left = area.left() + Extent(facing, 180);
    const double right = area.right() - Extent(facing, 0);
    const double top = area.top() + Extent(facing, 270);
    const double bottom = area.bottom() - Extent(facing, 90);
    return QPointF(left <= right ? std::clamp(center.x(), left, right) : center.x(),
                   top <= bottom ? std::clamp(center.y(), top, bottom) : center.y());
}

QFont LabelFont(const QWidget& widget) {
    QFont font = widget.font();
    font.setPixelSize(Theme::Active().metrics.typography.base_font_px);
    return font;
}

} // namespace

RadialMenu::RadialMenu(QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

// Dentro da janela, e não só da tela: no Wayland o programa não sabe onde a janela está na tela.
QRect RadialMenu::WindowBounds(const QPoint& global_center) const {
    const QScreen* screen = QGuiApplication::screenAt(global_center);
    const QRect screen_rect = screen ? screen->availableGeometry() : QRect();
    if (!parentWidget()) {
        return screen_rect;
    }
    const QRect window_rect = parentWidget()->window()->geometry();
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        return window_rect;   // cruzar com a tela erraria com dois monitores
    }
    const QRect shared = window_rect.intersected(screen_rect);
    return shared.isEmpty() ? window_rect : shared;
}

QRect RadialMenu::ParentBounds(const QRect& window_bounds) const {
    if (!parentWidget()) {
        return window_bounds;
    }
    const QRect parent(parentWidget()->mapToGlobal(QPoint(0, 0)), parentWidget()->size());
    const QRect visible = parent.intersected(window_bounds);
    const int needed = 2 * (kOuterRadiusPx + kEdgePx);
    return visible.width() >= needed && visible.height() >= needed ? visible : window_bounds;
}

void RadialMenu::ChooseFacing(const QPointF& global_center, const QRect& area, const QRect& window_bounds) {
    double best_cost = std::numeric_limits<double>::max();
    int best_facing = kFacings[0];
    QPointF best_center = global_center;
    for (const int facing : kFacings) {
        facing_degrees_ = facing;
        center_ = CenterInside(global_center, facing, area);
        const QPointF shift = center_ - global_center;
        double cost = std::hypot(shift.x(), shift.y());
        for (int i = 0; i < actions().size(); ++i) {
            if (!QRectF(window_bounds).contains(LabelRect(i))) {
                cost += kLabelPenaltyPx;
                break;
            }
        }
        if (cost < best_cost) {
            best_cost = cost;
            best_facing = facing;
            best_center = center_;
        }
    }
    facing_degrees_ = best_facing;
    center_ = best_center;
}

void RadialMenu::Popup(const QPoint& global_center) {
    const QRect window_bounds = WindowBounds(global_center);
    ChooseFacing(global_center, ParentBounds(window_bounds), window_bounds);

    // O widget cobre o arco e o maior nome em qualquer lado, sem sair da janela.
    const QFontMetrics metrics(LabelFont(*this));
    int label_width = 0;
    for (const QAction* action : actions()) {
        label_width = std::max(label_width, metrics.horizontalAdvance(action->text()));
    }
    const int reach_x = kOuterRadiusPx + kLabelGapPx + label_width + 2 * kLabelPadHPx + kEdgePx;
    const int reach_y = kOuterRadiusPx + kLabelGapPx + kLabelHeightPx + kEdgePx;
    const QRect box(center_.toPoint() - QPoint(reach_x, reach_y), QSize(2 * reach_x, 2 * reach_y));
    const QRect area = box.intersected(window_bounds);
    setGeometry(area);
    center_ -= area.topLeft();
    show();
    setFocus(Qt::PopupFocusReason);
}

double RadialMenu::SliceSpan() const {
    return std::numbers::pi / static_cast<double>(std::max<qsizetype>(1, actions().size()));
}

double RadialMenu::AngleAt(double position) const {
    // Abrindo para a esquerda ou para baixo o giro se inverte: a primeira fatia segue no alto ou à esquerda.
    const bool reversed = facing_degrees_ >= kQuarterTurnDeg && facing_degrees_ < kUpDeg;
    const double turn = position * SliceSpan() - Radians(kQuarterTurnDeg);
    return Radians(facing_degrees_) + (reversed ? -turn : turn);
}

QPointF RadialMenu::PointAt(double radius, double angle) const {
    return center_ + QPointF(radius * std::cos(angle), radius * std::sin(angle));
}

QPointF RadialMenu::SliceCenter(int index) const {
    return PointAt((kInnerRadiusPx + kOuterRadiusPx) / 2.0, AngleAt(index + 0.5));
}

int RadialMenu::SliceAt(const QPointF& pos) const {
    const QPointF offset = pos - center_;
    const double distance = std::hypot(offset.x(), offset.y());
    const int count = static_cast<int>(actions().size());
    if (count == 0 || distance < kDeadRadiusPx || distance > kOuterRadiusPx + kReachPx) {
        return kNoSlice;
    }
    const double angle = std::atan2(offset.y(), offset.x());
    for (int i = 0; i < count; ++i) {
        if (std::cos(angle - AngleAt(i + 0.5)) >= std::cos(SliceSpan() / 2)) {
            return i;
        }
    }
    return kNoSlice;
}

QPainterPath RadialMenu::SlicePath(int index) const {
    const double outer_gap = kSliceGapPx / 2.0 / kOuterRadiusPx / SliceSpan();
    const double inner_gap = kSliceGapPx / 2.0 / kInnerRadiusPx / SliceSpan();
    const auto add_arc = [this](QPainterPath& path, double radius, double from, double to) {
        // O QPainterPath mede em graus, no sentido anti-horário.
        const auto qt_degrees = [this](double position) {
            return -AngleAt(position) * kHalfTurnDeg / std::numbers::pi;
        };
        const QRectF box(center_.x() - radius, center_.y() - radius, 2 * radius, 2 * radius);
        path.arcTo(box, qt_degrees(from), qt_degrees(to) - qt_degrees(from));
    };
    QPainterPath path(PointAt(kInnerRadiusPx, AngleAt(index + inner_gap)));
    path.lineTo(PointAt(kOuterRadiusPx, AngleAt(index + outer_gap)));
    add_arc(path, kOuterRadiusPx, index + outer_gap, index + 1 - outer_gap);
    path.lineTo(PointAt(kInnerRadiusPx, AngleAt(index + 1 - inner_gap)));
    add_arc(path, kInnerRadiusPx, index + 1 - inner_gap, index + inner_gap);
    path.closeSubpath();
    return path;
}

// O nome encosta no arco pelo lado de fora: ao lado nas fatias laterais, em cima ou embaixo nas outras.
QRectF RadialMenu::LabelRect(int index) const {
    const QFontMetrics metrics(LabelFont(*this));
    const double label_width = metrics.horizontalAdvance(actions().at(index)->text()) + 2 * kLabelPadHPx;
    const double angle = AngleAt(index + 0.5);
    const QPointF anchor = PointAt(kOuterRadiusPx + kLabelGapPx, angle);
    // Em cada eixo: começa no arco, termina nele ou, quase no meio do lado, fica centrado.
    const auto start = [](double at, double length, double toward) {
        if (std::abs(toward) < kLabelCenteredBelow) {
            return at - length / 2.0;
        }
        return toward > 0.0 ? at : at - length;
    };
    return QRectF(start(anchor.x(), label_width, std::cos(angle)),
                  start(anchor.y(), kLabelHeightPx, std::sin(angle)), label_width, kLabelHeightPx);
}

void RadialMenu::paintEvent(QPaintEvent*) {
    const auto& spec = Theme::Active();
    const auto& colors = spec.colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setFont(LabelFont(*this));
    const QPen border(QColor(colors.border.standard), spec.metrics.shape.border_thin_px);

    const QList<QAction*> items = actions();
    for (int i = 0; i < items.size(); ++i) {
        const bool lit = i == highlighted_;
        painter.setPen(border);
        painter.setBrush(QColor(lit ? colors.brand.primary_menu_selected : colors.surface.elevated));
        painter.drawPath(SlicePath(i));

        QRectF icon_box(0, 0, kIconPx, kIconPx);
        icon_box.moveCenter(SliceCenter(i));
        if (items[i]->icon().isNull()) {
            painter.setPen(QColor(lit ? LiveTheme::TextOnSoftFill(spec) : colors.text.primary));
            painter.drawText(icon_box, Qt::AlignCenter | Qt::TextDontClip, items[i]->iconText());
        } else {
            items[i]->icon().paint(&painter, icon_box.toRect());
        }
    }
    if (highlighted_ == kNoSlice) {
        return;
    }
    QRectF label = LabelRect(highlighted_);
    const QRectF inside = QRectF(rect()).adjusted(kEdgePx, kEdgePx, -kEdgePx, -kEdgePx);
    label.moveLeft(std::max(inside.left(), std::min(label.left(), inside.right() - label.width())));
    label.moveTop(std::max(inside.top(), std::min(label.top(), inside.bottom() - label.height())));
    painter.setPen(border);
    painter.setBrush(QColor(colors.surface.elevated));
    painter.drawRoundedRect(label, spec.metrics.shape.radius_md_px, spec.metrics.shape.radius_md_px);
    painter.setPen(QColor(colors.text.primary));
    painter.drawText(label, Qt::AlignCenter, items[highlighted_]->text());
}

void RadialMenu::Highlight(int index) {
    if (index != highlighted_) {
        highlighted_ = index;
        update();
    }
}

void RadialMenu::Choose(int index) {
    QAction* action = index == kNoSlice ? nullptr : actions().value(index);
    close();   // antes da ação: ela pode abrir um aviso, que ficaria atrás do menu
    if (action) {
        action->trigger();
    }
}

void RadialMenu::mouseMoveEvent(QMouseEvent* event) {
    Highlight(SliceAt(event->position()));
}

void RadialMenu::mousePressEvent(QMouseEvent* event) {
    if (!rect().contains(event->position().toPoint())) {
        // Sem isto o Qt repassa o clique ao canvas e ele vira um ponto de tinta. O Qt apaga o atributo a
        // cada evento de mouse: tem de ser aqui.
        setAttribute(Qt::WA_NoMouseReplay);
        close();
        return;
    }
    pressed_ = true;
    Highlight(SliceAt(event->position()));
}

void RadialMenu::mouseReleaseEvent(QMouseEvent* event) {
    // Só o soltar de um clique que nasceu aqui: o do botão que abriu o menu não escolhe nada.
    if (pressed_) {
        Choose(SliceAt(event->position()));
    }
}

void RadialMenu::keyPressEvent(QKeyEvent* event) {
    const int count = static_cast<int>(actions().size());
    switch (event->key()) {
        case Qt::Key_Down:
            Highlight((highlighted_ + 1) % std::max(1, count));
            break;
        case Qt::Key_Up:
            Highlight(highlighted_ <= 0 ? count - 1 : highlighted_ - 1);
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (highlighted_ != kNoSlice) {
                Choose(highlighted_);
            }
            break;
        case Qt::Key_Escape:
            close();
            break;
        default:
            break;
    }
}

void RadialMenu::leaveEvent(QEvent*) {
    Highlight(kNoSlice);
}

} // namespace Draw
