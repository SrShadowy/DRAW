#include "zone_frame.hpp"
#include "../common/border_rect.hpp"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "drag_strip.hpp"
#include "piece_bank.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include "tool_options.hpp"
#include <QEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kLinePx = 1;
constexpr int kPanelGapPx = 1;   // entre painéis já existe a beirada de puxar
constexpr int kOverlayRadiusPx = 10;
constexpr int kTabsStretch = 3;   // as abas ganham mais do que o espaço vazio ao lado
constexpr int kButtonRadiusExtraPx = 2;

// O tema da janela continua mandando nas cores; aqui só muda a FORMA das peças soltas numa zona: sem
// moldura em volta de cada uma e com o destaque suave no que está ligado.
QString PieceStyle() {
    const ThemeSpec& theme = Theme::Active();
    const auto& c = theme.colors;
    return QStringLiteral(
        "#zoneContent { background: transparent; }"
        "QMenuBar, QStatusBar { background: transparent; border: none; }"
        "QToolButton[zoneButton=\"true\"] { background: transparent; color: %1; border: none; border-radius: %2px;"
        " padding: 5px 8px; }"
        "QToolButton[zoneButton=\"true\"]:hover { background: %3; }"
        "QToolButton[zoneButton=\"true\"]:checked, QToolButton[zoneButton=\"true\"]:pressed"
        " { background: %4; color: %5; }"
        "QToolButton[zoneButton=\"true\"]::menu-indicator { image: none; }"
        // Liga e desliga com setinha de escolher o tipo: a setinha não ganha moldura nem fundo próprios.
        "QToolButton[zoneButton=\"true\"][popupMode=\"1\"] { padding-right: 20px; }"
        "QToolButton[zoneButton=\"true\"]::menu-button { background: transparent; border: none; width: 18px; }"
        "QToolButton#zoneMenuButton { padding: 7px 12px; font-size: %9px; font-weight: 600; }"
        "#zoneToolGrid QToolButton { padding: 2px; }"
        "#DocTabBar::tab { background: transparent; color: %6; border: none; border-radius: %2px;"
        " margin: 5px 2px; padding: 5px 10px; }"
        "#DocTabBar::tab:selected { background: %7; color: %1; border: none; }"
        // As setas de rolar as abas: fundo cheio, para a aba cortada sumir por baixo delas.
        "#DocTabBar::scroller { width: 48px; }"
        "#ScrollLeftButton, #ScrollRightButton { background: %8; border: none; padding: 0; }"
        "#ScrollLeftButton:hover:enabled, #ScrollRightButton:hover:enabled { background: %3; border-radius: %2px; }"
        "#ScrollLeftButton::left-arrow { image: url(:/icons/arrow-left.png); width: 12px; height: 12px; }"
        "#ScrollRightButton::right-arrow { image: url(:/icons/arrow-right.png); width: 12px; height: 12px; }"
        "#ScrollLeftButton::left-arrow:disabled, #ScrollRightButton::right-arrow:disabled { image: none; }"
        "QComboBox[zoneCombo=\"true\"] { padding: 1px 6px; }")
        .arg(c.text.primary, QString::number(theme.metrics.shape.radius_lg_px + kButtonRadiusExtraPx),
             c.surface.control_hover, c.brand.primary_soft_bg, c.brand.primary_soft_text, c.text.secondary,
             c.surface.control, c.surface.window)
        .arg(theme.metrics.typography.subtitle_font_px);
}

} // namespace

ZoneFrame::ZoneFrame(ZoneId id, PieceBank& bank, QWidget* parent) : QFrame(parent), id_(id), bank_(bank) {
    setObjectName(QStringLiteral("zoneFrame%1").arg(static_cast<int>(id)));
    setStyleSheet(QStringLiteral("#%1 { background: transparent; border: none; }").arg(objectName()));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    content_ = new QWidget(this);
    if (IsHorizontal(id)) {
        layout_ = new QHBoxLayout(content_);
        outer->addWidget(content_);
    } else {
        layout_ = new QVBoxLayout(content_);
        scroll_ = new QScrollArea(this);
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll_->setWidgetResizable(true);
        scroll_->setWidget(content_);
        if (IsLeftSide(id)) {   // a barra de rolar vai para o lado de fora: no de dentro se puxa a largura
            scroll_->setLayoutDirection(Qt::RightToLeft);
            content_->setLayoutDirection(Qt::LeftToRight);
        }
        // Só o fundo destas duas; as peças de dentro continuam com o do tema.
        scroll_->viewport()->setAutoFillBackground(false);
        content_->setAutoFillBackground(false);
        outer->addWidget(scroll_);
    }
    content_->setObjectName(QStringLiteral("zoneContent"));
    ApplyPieceStyle();   // quem pinta o fundo é a moldura (paintEvent), senão os cantos saem quadrados
    layout_->setContentsMargins(kColumnMarginPx, kColumnMarginPx, kColumnMarginPx, kColumnMarginPx);
    layout_->setSpacing(kGapPx);
    stack_ = new PanelStack(*layout_, *content_, true, this);
    connect(stack_, &PanelStack::gripMade, this, &ZoneFrame::gripMade);
    connect(stack_, &PanelStack::floatRequested, this, &ZoneFrame::floatRequested);
    connect(stack_, &PanelStack::closeRequested, this, &ZoneFrame::closeRequested);
    connect(stack_, &PanelStack::menuRequested, this, &ZoneFrame::menuRequested);
    connect(stack_, &PanelStack::heightsChanged, this, &ZoneFrame::heightsChanged);
    if (!IsHorizontal(id)) {
        MakeWidthStrip();
        top_strip_ = MakeHeightStrip(-1);
        bottom_strip_ = MakeHeightStrip(1);
    }
    MakePin();
    more_ = MakeBarButton(QStringLiteral("»"), QString(), this);
    more_->setFixedWidth(kMoreButtonWidthPx);
    more_->hide();
    connect(more_, &QToolButton::clicked, this, [this]() { emit overflowRequested(OverflowPieces(), more_); });
}

void ZoneFrame::MakeWidthStrip() {
    width_strip_ = new DragStrip(Qt::Horizontal, this);
    width_strip_->setObjectName(QStringLiteral("columnWidthStrip"));
    width_strip_->setToolTip(UiText::tr("Arraste para mudar a largura"));
    connect(width_strip_, &DragStrip::started, this, [this]() { width_at_start_ = width(); });
    connect(width_strip_, &DragStrip::dragged, this, [this](int delta) {
        emit widthDragged(width_at_start_ + (IsLeftSide(id_) ? delta : -delta));
    });
    connect(width_strip_, &DragStrip::finished, this, &ZoneFrame::widthSettled);
}

// `direction`: para onde se puxa para crescer (-1 = para cima).
DragStrip* ZoneFrame::MakeHeightStrip(int direction) {
    auto* strip = new DragStrip(Qt::Vertical, this);
    strip->setObjectName(direction < 0 ? QStringLiteral("columnTopStrip") : QStringLiteral("columnBottomStrip"));
    strip->setToolTip(UiText::tr("Arraste para mudar a altura"));
    connect(strip, &DragStrip::started, this, [this]() { height_at_start_ = height(); });
    // A coluna fica no meio da tela e cresce para os dois lados: em dobro, a beirada segue a mão.
    connect(strip, &DragStrip::dragged, this, [this, direction](int delta) {
        emit heightDragged(height_at_start_ + 2 * direction * delta);
    });
    connect(strip, &DragStrip::finished, this, &ZoneFrame::widthSettled);
    return strip;
}

void ZoneFrame::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    PlaceStrips();
}

void ZoneFrame::PlaceStrips() {
    if (!width_strip_) {
        return;
    }
    const int drawing_side = IsLeftSide(id_) ? width() - kDragStripPx : 0;
    width_strip_->setGeometry(drawing_side, 0, kDragStripPx, height());
    width_strip_->raise();
    top_strip_->setGeometry(0, 0, width(), kDragStripPx);
    bottom_strip_->setGeometry(0, height() - kDragStripPx, width(), kDragStripPx);
    for (DragStrip* strip : {top_strip_, bottom_strip_}) {
        strip->setVisible(overlay_ && HoldsPanels());
        strip->raise();
    }
}

void ZoneFrame::Clear() {
    for (const QPointer<QWidget>& widget : borrowed_) {
        // Quem levou a peça para outra zona ou para um painel aberto já é o dono dela.
        if (widget && isAncestorOf(widget)) {
            bank_.Park(widget);
        }
    }
    borrowed_.clear();
    shown_.clear();
    stack_->Clear();
    for (QToolButton* own : {more_, pin_}) {
        own->setParent(this);
        own->hide();
    }
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget(); widget && widget != more_ && widget != pin_ && content_->isAncestorOf(widget)) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

void ZoneFrame::SetContents(const InterfaceSpec& spec) {
    Clear();
    zone_ = spec.At(id_);
    tool_names_ = spec.tool_names;
    const bool horizontal = IsHorizontal(id_);
    if (horizontal) {
        // A linha do lado do desenho (paintEvent) fica livre: as peças têm fundo e a cobririam aos pedaços.
        const bool line_on_top = id_ == ZoneId::Bottom;
        layout_->setContentsMargins(kBarSideMarginPx, line_on_top ? kLinePx : 0, kBarSideMarginPx, line_on_top ? 0 : kLinePx);
    }
    layout_->setSpacing(horizontal || zone_.size < kNarrowColumnPx ? kGapPx : kPanelGapPx);
    bool stretches = false;
    for (const QString& id : zone_.pieces) {
        AddPiece(id, spec);
        stretches = stretches || IsSpacer(id);
    }
    if (horizontal) {
        layout_->addWidget(more_);
    }
    // Painéis enchem a coluna; só ferramentas ou botões ficam juntos no começo, como as abas com o + delas.
    const bool tabs_alone = TabsHugContents() && !zone_.pieces.contains(QStringLiteral("pinc"));
    if (!stretches && (!HasElasticPiece() || tabs_alone)) {
        layout_->addStretch(1);
    }
    layout_->addWidget(pin_, 0, Qt::AlignCenter);
    pin_->hide();   // quem mostra é o SetPin
}

bool ZoneFrame::ShowsAsButton(const PieceInfo& info) const {
    return info.shape == PieceShape::Panel && (IsHorizontal(id_) || zone_.size < kNarrowColumnPx);
}

void ZoneFrame::AddButton(const PieceInfo& info, const QString& id) {
    auto* button = new PieceButton(id, UiText::tr(info.name), UiText::tr(info.hint), content_);
    if (!IsHorizontal(id_)) {
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    }
    button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    connect(button, &QToolButton::clicked, this, [this, id, button]() { emit panelRequested(id, button); });
    layout_->addWidget(button);
    shown_.push_back({id, button, true, true, false});
    emit gripMade(button, id);
}

void ZoneFrame::AddPiece(const QString& id, const InterfaceSpec& spec) {
    const PieceInfo* info = FindPiece(id);
    if (!info) {
        return;
    }
    if (info->shape == PieceShape::Spacer) {
        auto* spacer = new QWidget(content_);
        layout_->addWidget(spacer, IsHorizontal(id_) ? 1 : kUnmeasuredHeightPx);
        stack_->Interrupt();
        shown_.push_back({id, spacer, false, true, false});
        return;
    }
    if (ShowsAsButton(*info)) {
        AddButton(*info, id);
        return;
    }
    QWidget* widget = bank_.Take(id);
    if (!widget) {
        return;
    }
    borrowed_.push_back(widget);
    if (info->shape == PieceShape::Panel) {
        QWidget* box = stack_->Add(id, widget, spec);
        const bool tabbed = !shown_.empty() && shown_.back().widget == box;
        shown_.push_back({id, box, false, true, tabbed});
        return;
    }
    stack_->Interrupt();
    if (auto* grid = qobject_cast<ToolGrid*>(widget)) {
        grid->ShowFavorites(!IsHorizontal(id_) && !spec.Shows(QStringLiteral("pinc")));
        grid->SetSingleRow(IsHorizontal(id_));
        grid->SetNames(tool_names_ && !IsHorizontal(id_));
    }
    if (auto* options = qobject_cast<ToolOptions*>(widget)) {
        options->SetSingleRow(IsHorizontal(id_));
    }
    const bool tabs_hug = TabsHugContents();
    if (auto* tabs = qobject_cast<QTabBar*>(widget)) {
        tabs->setExpanding(false);   // cada aba do tamanho do nome, não da barra
        tabs->setDrawBase(false);
        QSizePolicy policy = tabs->sizePolicy();
        policy.setHorizontalPolicy(tabs_hug ? QSizePolicy::Maximum : QSizePolicy::Preferred);
        tabs->setSizePolicy(policy);
    }
    const bool centered = IsHorizontal(id_) && (id == "menu" || id == "menub");
    // Ao lado dos favoritos cada um pede a sua largura, sem proporção fixa: faltando espaço, quem encolhe
    // é o maior (as abas, que rolam).
    const bool asks_width = tabs_hug && (id == "abas" || id == "pinc");
    const int stretch = asks_width ? 0 : id == "abas" ? kTabsStretch : IsElastic(id) ? 1 : 0;
    layout_->addWidget(widget, stretch, centered ? Qt::AlignVCenter : Qt::Alignment());
    widget->show();
    shown_.push_back({id, widget, false, true, false});
}

void ZoneFrame::SetOverlay(bool overlay) {
    overlay_ = overlay;
    const int margin = overlay ? kOverlayMarginPx : 0;
    layout()->setContentsMargins(margin, margin, margin, margin);
    PlaceStrips();
    update();
}

void ZoneFrame::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    const ThemePalette& colors = Theme::Active().colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, overlay_);
    // A mesma cor do fundo das peças: com outra, cada uma aparece como um remendo.
    painter.setBrush(QColor(colors.surface.window));
    painter.setPen(overlay_ ? QPen(QColor(colors.border.standard)) : QPen(Qt::NoPen));
    const QRectF area = BorderRect(rect());
    if (overlay_) {
        painter.drawRoundedRect(area, kOverlayRadiusPx, kOverlayRadiusPx);
    } else {
        painter.fillRect(rect(), painter.brush());
        // Uma linha só, do lado do desenho.
        const QRect line = id_ == ZoneId::Bottom ? QRect(0, 0, width(), kLinePx)
                           : IsHorizontal(id_)   ? QRect(0, height() - kLinePx, width(), kLinePx)
                           : IsLeftSide(id_)     ? QRect(width() - kLinePx, 0, kLinePx, height())
                                                 : QRect(0, 0, kLinePx, height());
        painter.fillRect(line, QColor(colors.border.subtle));
    }
}

void ZoneFrame::ApplyPieceStyle() {
    const QString style = PieceStyle();
    if (content_->styleSheet() != style) {
        content_->setStyleSheet(style);
    }
}

void ZoneFrame::changeEvent(QEvent* event) {
    QFrame::changeEvent(event);
    if (event->type() == QEvent::StyleChange && content_) {
        ApplyPieceStyle();
        update();
    }
}

} // namespace Draw::Zones
