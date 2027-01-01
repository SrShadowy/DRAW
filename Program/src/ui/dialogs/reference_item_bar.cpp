#include "reference_item_bar.hpp"

#include "../canvas/canvas_input_filter.hpp"
#include "../common/stroke_icon.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QToolButton>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kButtonPx = 30;
constexpr int kIconPx = 17;
constexpr int kSwatchPx = 18;
constexpr int kSwatches = 5;
constexpr int kPadPx = 4;
constexpr int kGapPx = 10;    // da imagem
constexpr int kEdgePx = 6;    // da borda da área

QString BarStyle() {
    const ThemePalette& c = Theme::Active().colors;
    return QStringLiteral("#referenceItemBar { background: %1; border: 1px solid %2; border-radius: 10px; }"
                          "#referenceItemBar QToolButton { background: transparent; border: none; border-radius: 7px; padding: 0; }"
                          "#referenceItemBar QToolButton:hover { background: %3; }"
                          "#referenceItemBar QToolButton:checked { background: %4; }"
                          "#referenceItemBar QToolButton[wide=\"true\"] { padding: 0 8px 0 6px; color: %5; font-weight: 600; }")
        .arg(c.surface.window, c.border.standard, c.surface.control_hover, c.brand.primary_soft_bg, c.text.primary);
}

} // namespace

ReferenceItemBar::ReferenceItemBar(QWidget* parent, std::function<void(ReferenceAction)> chosen,
                                   std::function<void(const QColor&)> color_chosen)
    : QFrame(parent), chosen_(std::move(chosen)), color_chosen_(std::move(color_chosen)) {
    setObjectName(QStringLiteral("referenceItemBar"));
    setCursor(Qt::ArrowCursor);
    setAttribute(Qt::WA_NoMousePropagation);
    setFocusPolicy(Qt::NoFocus);
    layout_ = new QHBoxLayout(this);
    layout_->setContentsMargins(kPadPx, kPadPx, kPadPx, kPadPx);
    layout_->setSpacing(2);
    using enum ReferenceAction;
    AddButton(Link, "M10 14a4 4 0 0 0 6 0l3-3a4 4 0 0 0-6-6l-1 1M14 10a4 4 0 0 0-6 0l-3 3a4 4 0 0 0 6 6l1-1",
              UiText::tr("Ligar a uma parte do desenho"), true);
    AddButton(Pin, "M9 4h6l-1 6 3 3H7l3-3zM12 13v7", UiText::tr("Fixar na tela: não acompanha o zoom do desenho"), true);
    AddButton(ToDesk, "M4 18V6h9M20 10v8h-9M9 15l11-11M15 4h5v5", UiText::tr("Tirar do quadro e pôr solta ao lado do desenho"), false);
    AddButton(ToBoard, "M3 5h18v14H3zM15 9l-5 5M10 10v4h4", UiText::tr("Guardar no quadro de referências"), false);
    AddButton(Detail, "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 0 1 0-13M15.5 15.5L21 21M10.5 8v5M8 10.5h5",
              UiText::tr("Ver os detalhes de perto"), true);
    AddButton(Mirror, "M12 4v16M9 7l-6 10h6zM15 7l6 10h-6z", UiText::tr("Espelhar"), true);
    AddButton(Gray, "M12 4a8 8 0 1 0 0 16zM12 4a8 8 0 0 1 0 16M12 8h6M12 12h8M12 16h6", UiText::tr("Ver em preto e branco"), true);
    AddButton(Crop, "M7 3v14h14M3 7h14v14", UiText::tr("Recortar: arraste sobre a parte que interessa"), true);
    AddButton(Whole, "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5M9 9h6v6H9z", UiText::tr("Voltar a ver a imagem inteira"), false);
    AddButton(Grid, "M4 4h16v16H4zM4 9.3h16M4 14.7h16M9.3 4v16M14.7 4v16",
              UiText::tr("Grade na referência e na parte ligada do desenho"), true);
    AddButton(Line, "M5 19L19 5M4 20h2v-2H4zM18 6h2V4h-2z",
              UiText::tr("Linhas: risque na referência e elas saem iguais no desenho"), true);
    AddButton(Overlay, "M4 4h11v11H4zM9 9h11v11H9z", UiText::tr("Mostrar transparente em cima do desenho"), true);
    AddButton(Write, "M4 20l1-4L16 5l3 3L8 19zM14 7l3 3", UiText::tr("Escrever na nota"), false);
    AddButton(Front, "M8 8h12v12H8zM4 14V4h10", UiText::tr("Trazer para a frente"), false);
    AddButton(Remove, "M5 7h14M9 7V4h6v3M7 7l1 13h8l1-13M10 11v5M14 11v5", UiText::tr("Tirar (Delete)"), false);
    for (const ReferenceAction action : {Link, Pin}) {   // o mais usado na mesa vai escrito
        buttons_[action]->setProperty("wide", true);
    }
    for (int i = 0; i < kSwatches; ++i) {
        auto* swatch = new QToolButton(this);
        swatch->setFixedSize(kSwatchPx, kSwatchPx);
        swatch->setFocusPolicy(Qt::NoFocus);
        swatch->installEventFilter(this);
        connect(swatch, &QToolButton::clicked, this, [this, i]() { color_chosen_(colors_[i]); });
        layout_->addWidget(swatch);
        swatches_.append(swatch);
    }
    SetColors({});
    LiveTheme::Style(*this, &BarStyle);
    hide();
}

void ReferenceItemBar::AddButton(ReferenceAction action, const char* stroke, const QString& tip, bool checkable) {
    auto* button = new QToolButton(this);
    button->setIcon(ThemedStrokeIcon(QLatin1String(stroke)));
    button->setIconSize(QSize(kIconPx, kIconPx));
    button->setFixedSize(kButtonPx, kButtonPx);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setCheckable(checkable);
    button->setFocusPolicy(Qt::NoFocus);
    button->installEventFilter(this);
    connect(button, &QToolButton::clicked, this, [this, action]() { chosen_(action); });
    layout_->addWidget(button);
    buttons_[action] = button;
}

QAbstractButton* ReferenceItemBar::Button(ReferenceAction action) const {
    return buttons_.at(action);
}

void ReferenceItemBar::Offer(const QList<ReferenceAction>& actions, const QList<ReferenceAction>& on) {
    for (const auto& [action, button] : buttons_) {
        button->setVisible(actions.contains(action));
        button->setChecked(on.contains(action));
    }
    buttons_[ReferenceAction::Link]->setText(on.contains(ReferenceAction::Link) ? UiText::tr("Desligar") : UiText::tr("Ligar"));
    buttons_[ReferenceAction::Pin]->setText(UiText::tr("Fixar"));
}

void ReferenceItemBar::SetColors(const QList<QColor>& colors) {
    colors_ = colors;
    for (int i = 0; i < swatches_.size(); ++i) {
        const bool used = i < colors.size();
        swatches_[i]->setVisible(used);
        if (used) {
            swatches_[i]->setToolTip(UiText::tr("Usar a cor %1").arg(colors[i].name().toUpper()));
            swatches_[i]->setStyleSheet(
                QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(128,128,128,120); border-radius: 9px; }")
                    .arg(colors[i].name()));
        }
    }
}

void ReferenceItemBar::PlaceNear(const QRectF& item, const QRect& area) {
    SetCompact(false);
    if (sizeHint().width() > area.width() - 2 * kEdgePx) {
        SetCompact(true);   // canvas estreito: só os ícones, sem as cores
    }
    const QSize size = sizeHint();
    const double above = item.top() - kGapPx - size.height();
    const double y = above >= area.top() + kEdgePx ? above : item.bottom() + kGapPx;
    const int right = std::max(area.left() + kEdgePx, area.right() - kEdgePx - size.width());
    const int low = std::max(area.top() + kEdgePx, area.bottom() - kEdgePx - size.height());
    setGeometry(QRect(QPoint(std::clamp(static_cast<int>(item.center().x()) - size.width() / 2, area.left() + kEdgePx, right),
                             std::clamp(static_cast<int>(y), area.top() + kEdgePx, low)), size));
    show();
    raise();
}

void ReferenceItemBar::SetCompact(bool on) {
    for (const ReferenceAction action : {ReferenceAction::Link, ReferenceAction::Pin}) {
        QToolButton& button = *buttons_[action];
        button.setToolButtonStyle(on ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
        button.setMinimumWidth(kButtonPx);
        button.setMaximumWidth(on ? kButtonPx : QWIDGETSIZE_MAX);
    }
    for (int i = 0; i < swatches_.size(); ++i) {
        swatches_[i]->setVisible(!on && i < colors_.size());
    }
    layout_->invalidate();
    layout_->activate();
}

bool ReferenceItemBar::eventFilter(QObject* watched, QEvent* event) {
    auto* button = static_cast<QAbstractButton*>(watched);
    switch (event->type()) {
    case QEvent::TabletPress:
        tablet_seen_ = true;
        button->setDown(true);
        event->accept();
        return true;
    case QEvent::TabletMove:
        event->accept();
        return true;
    case QEvent::TabletRelease: {
        const bool inside = button->rect().contains(static_cast<QTabletEvent*>(event)->position().toPoint());
        event->accept();
        if (button->isDown()) {
            button->setDown(false);
            if (inside) {
                button->click();
            }
        }
        return true;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        return ShouldIgnoreMouse(*static_cast<QMouseEvent*>(event), tablet_seen_);   // cópia da caneta
    default:
        return false;
    }
}

void ReferenceItemBar::tabletEvent(QTabletEvent* event) {
    event->accept();
}

void ReferenceItemBar::mousePressEvent(QMouseEvent* event) {
    event->accept();
}

} // namespace Draw
