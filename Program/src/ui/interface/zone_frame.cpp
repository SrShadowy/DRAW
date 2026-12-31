#include "zone_frame.hpp"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "drag_strip.hpp"
#include "piece_bank.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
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
        "#zoneToolGrid QToolButton { padding: 2px; }"
        "#DocTabBar::tab { background: transparent; color: %6; border: none; border-radius: %2px;"
        " margin: 5px 2px; padding: 5px 10px; }"
        "#DocTabBar::tab:selected { background: %7; color: %1; border: none; }")
        .arg(c.text.primary, QString::number(theme.metrics.shape.radius_lg_px + kButtonRadiusExtraPx),
             c.surface.control_hover, c.brand.primary_soft_bg, c.brand.primary_soft_text, c.text.secondary,
             c.surface.control);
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
    connect(stack_, &PanelStack::menuRequested, this, &ZoneFrame::menuRequested);
    connect(stack_, &PanelStack::heightsChanged, this, &ZoneFrame::heightsChanged);
    if (!IsHorizontal(id)) {
        MakeWidthStrip();
    }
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

void ZoneFrame::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    if (width_strip_) {   // do lado do desenho
        width_strip_->setGeometry(IsLeftSide(id_) ? width() - kDragStripPx : 0, 0, kDragStripPx, height());
        width_strip_->raise();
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
    more_->setParent(this);
    more_->hide();
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget(); widget && widget != more_ && content_->isAncestorOf(widget)) {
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
        layout_->setContentsMargins(kBarSideMarginPx, 0, kBarSideMarginPx, 0);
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
    // Painéis enchem a coluna; só ferramentas ou botões ficam juntos no começo.
    if (!stretches && !HasElasticPiece()) {
        layout_->addStretch(1);
    }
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
        grid->SetSingleRow(IsHorizontal(id_));
        grid->SetNames(tool_names_ && !IsHorizontal(id_));
    }
    if (auto* tabs = qobject_cast<QTabBar*>(widget)) {
        tabs->setExpanding(false);   // cada aba do tamanho do nome, não da barra
        tabs->setDrawBase(false);
    }
    const bool centered = IsHorizontal(id_) && (id == "menu" || id == "menub");
    layout_->addWidget(widget, id == "abas" ? kTabsStretch : IsElastic(id) ? 1 : 0, centered ? Qt::AlignVCenter : Qt::Alignment());
    widget->show();
    shown_.push_back({id, widget, false, true, false});
}

void ZoneFrame::SetOverlay(bool overlay) {
    overlay_ = overlay;
    const int margin = overlay ? kOverlayMarginPx : 0;
    layout()->setContentsMargins(margin, margin, margin, margin);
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
    const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (overlay_) {
        painter.drawRoundedRect(area, kOverlayRadiusPx, kOverlayRadiusPx);
    } else {
        painter.fillRect(rect(), painter.brush());
        // Uma linha só, do lado do desenho.
        const QRect line = id_ == ZoneId::Bottom ? QRect(0, 0, width(), 1)
                           : IsHorizontal(id_)   ? QRect(0, height() - 1, width(), 1)
                           : IsLeftSide(id_)     ? QRect(width() - 1, 0, 1, height())
                                                 : QRect(0, 0, 1, height());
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
