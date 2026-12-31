#include "zone_frame.hpp"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "piece_bank.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kBarSideMarginPx = 6;
constexpr int kColumnMarginPx = 4;
constexpr int kGapPx = 6;
constexpr int kOverlayMarginPx = 6;
constexpr int kOverlayRadiusPx = 10;
constexpr int kMoreButtonWidthPx = 40;
constexpr int kMinSpacerPx = 12;
// Painel sem altura mínima própria (lista) ainda precisa mostrar alguma coisa.
constexpr int kMinPanelHeightPx = 110;
constexpr int kMinBarTabsPx = 240;
constexpr int kTabsStretch = 3;   // as abas ganham mais do que o espaço vazio ao lado
constexpr int kButtonRadiusExtraPx = 2;

// Peças que nunca vão para o "»": sem elas não há como chegar ao resto do programa.
bool AlwaysShown(const QString& id) {
    return id == "menu" || id == "menub";
}

bool IsElastic(const QString& id) {
    const PieceInfo* info = FindPiece(id);
    return (info && info->shape == PieceShape::Panel) || id == "abas" || id == "status" || id == "rapida";
}

int BarWidthOf(const QString& id, const QWidget& widget) {
    if (IsSpacer(id)) {
        return kMinSpacerPx;
    }
    if (id == "abas" || id == "status" || id == "rapida") {
        return std::max(kMinBarTabsPx, widget.minimumWidth());   // encolhem e rolam sozinhas
    }
    return std::max(widget.sizeHint().width(), widget.minimumWidth());
}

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
        // Só o fundo destas duas; as peças de dentro continuam com o do tema.
        scroll_->viewport()->setAutoFillBackground(false);
        content_->setAutoFillBackground(false);
        outer->addWidget(scroll_);
    }
    content_->setObjectName(QStringLiteral("zoneContent"));
    ApplyPieceStyle();   // quem pinta o fundo é a moldura (paintEvent), senão os cantos saem quadrados
    layout_->setContentsMargins(kColumnMarginPx, kColumnMarginPx, kColumnMarginPx, kColumnMarginPx);
    layout_->setSpacing(kGapPx);
    more_ = MakeBarButton(QStringLiteral("»"), QString(), this);
    more_->setFixedWidth(kMoreButtonWidthPx);
    more_->hide();
    connect(more_, &QToolButton::clicked, this, [this]() { emit overflowRequested(OverflowPieces(), more_); });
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

void ZoneFrame::SetContents(const ZoneSpec& zone, bool tool_names) {
    Clear();
    zone_ = zone;
    tool_names_ = tool_names;
    const bool horizontal = IsHorizontal(id_);
    if (horizontal) {
        layout_->setContentsMargins(kBarSideMarginPx, 0, kBarSideMarginPx, 0);
    }
    bool stretches = false;
    for (const QString& id : zone.pieces) {
        AddPiece(id);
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

void ZoneFrame::AddPiece(const QString& id) {
    const PieceInfo* info = FindPiece(id);
    if (!info) {
        return;
    }
    if (info->shape == PieceShape::Spacer) {
        auto* spacer = new QWidget(content_);
        layout_->addWidget(spacer, 1);
        shown_.push_back({id, spacer, false, true});
        return;
    }
    if (ShowsAsButton(*info)) {
        auto* button = new PieceButton(id, UiText::tr(info->name), UiText::tr(info->hint), content_);
        if (!IsHorizontal(id_)) {
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        }
        button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        connect(button, &QToolButton::clicked, this, [this, id, button]() { emit panelRequested(id, button); });
        layout_->addWidget(button);
        shown_.push_back({id, button, true, true});
        return;
    }
    QWidget* widget = bank_.Take(id);
    if (!widget) {
        return;
    }
    borrowed_.push_back(widget);
    if (auto* grid = qobject_cast<ToolGrid*>(widget)) {
        grid->SetSingleRow(IsHorizontal(id_));
        grid->SetNames(tool_names_ && !IsHorizontal(id_));
    }
    if (auto* tabs = qobject_cast<QTabBar*>(widget)) {
        tabs->setExpanding(false);   // cada aba do tamanho do nome, não da barra
        tabs->setDrawBase(false);
    }
    const bool panel = info->shape == PieceShape::Panel;
    QWidget* placed = panel ? WrapPanel(*info, widget) : widget;
    const bool centered = IsHorizontal(id_) && (id == "menu" || id == "menub");
    layout_->addWidget(placed, id == "abas" ? kTabsStretch : IsElastic(id) ? 1 : 0, centered ? Qt::AlignVCenter : Qt::Alignment());
    placed->show();
    widget->show();
    shown_.push_back({id, placed, false, true});
}

QWidget* ZoneFrame::WrapPanel(const PieceInfo& info, QWidget* content) {
    auto* box = new QWidget(content_);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(2);
    auto* title = new QLabel(UiText::tr(info.name), box);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    title->setContentsMargins(kGapPx, 2, 0, 0);
    column->addWidget(title);
    column->addWidget(content, 1);
    box->setMinimumHeight(std::max(kMinPanelHeightPx, box->minimumSizeHint().height()));
    return box;
}

void ZoneFrame::SetOverlay(bool overlay) {
    overlay_ = overlay;
    const int margin = overlay ? kOverlayMarginPx : 0;
    layout()->setContentsMargins(margin, margin, margin, margin);
    update();
}

int ZoneFrame::Thickness() const {
    const int margins = overlay_ ? 2 * kOverlayMarginPx : 0;
    if (IsHorizontal(id_)) {
        int needed = 0;
        for (const ShownPiece& piece : shown_) {
            if (piece.widget && !IsSpacer(piece.id)) {
                needed = std::max(needed, piece.widget->minimumSizeHint().height());
                needed = std::max(needed, piece.widget->minimumHeight());
            }
        }
        return std::max(zone_.size, needed + margins);
    }
    int needed = 0;
    for (const ShownPiece& piece : shown_) {
        if (piece.widget) {
            needed = std::max(needed, piece.widget->minimumSizeHint().width());
        }
    }
    return std::clamp(needed + 2 * kColumnMarginPx + margins, zone_.size, std::max(zone_.size, kMaxColumnPx));
}

int ZoneFrame::ColumnHeight() const {
    int total = 2 * kColumnMarginPx;
    const int inner = std::max(1, width() - 2 * kColumnMarginPx - (overlay_ ? 2 * kOverlayMarginPx : 0));
    for (const ShownPiece& piece : shown_) {
        if (!piece.widget) {
            continue;
        }
        const auto* grid = qobject_cast<const ToolGrid*>(piece.widget.data());
        const int wanted = grid ? grid->HeightFor(inner)
                                : std::max(piece.widget->minimumSizeHint().height(), piece.widget->minimumHeight());
        total += wanted + kGapPx;
    }
    return total;
}

int ZoneFrame::WantedLength() const {
    const int margins = overlay_ ? 2 * kOverlayMarginPx : 0;
    if (!IsHorizontal(id_)) {
        return ColumnHeight() + margins;
    }
    int total = 2 * kBarSideMarginPx + margins;
    for (const ShownPiece& piece : shown_) {
        if (piece.widget) {
            total += BarWidthOf(piece.id, *piece.widget) + kGapPx;
        }
    }
    return total;
}

bool ZoneFrame::HasElasticPiece() const {
    return std::any_of(shown_.begin(), shown_.end(), [](const ShownPiece& piece) {
        return !piece.as_button && IsElastic(piece.id);
    });
}

bool ZoneFrame::Stretches() const {
    return std::any_of(shown_.begin(), shown_.end(), [](const ShownPiece& piece) {
        return IsSpacer(piece.id) || piece.id == "status" || piece.id == "rapida";
    });
}

void ZoneFrame::FitContents() {
    if (IsHorizontal(id_)) {
        FitBar();
    } else {
        FitColumn();
    }
}

void ZoneFrame::FitBar() {
    int missing = WantedLength() - width();
    if (missing > 0) {
        missing += kMoreButtonWidthPx + kGapPx;
    }
    for (ShownPiece& piece : shown_) {
        piece.shown = true;
    }
    for (auto it = shown_.rbegin(); it != shown_.rend() && missing > 0; ++it) {
        if (IsSpacer(it->id) || AlwaysShown(it->id) || !it->widget) {
            continue;
        }
        it->shown = false;
        missing -= BarWidthOf(it->id, *it->widget) + kGapPx;
    }
    for (const ShownPiece& piece : shown_) {
        if (piece.widget) {
            piece.widget->setVisible(piece.shown);
        }
    }
    QStringList names;
    for (const QString& id : OverflowPieces()) {
        names << UiText::tr(FindPiece(id)->name);
    }
    more_->setVisible(!names.isEmpty());
    more_->setToolTip(UiText::tr("Não couberam: %1").arg(names.join(QStringLiteral(", "))));
}

void ZoneFrame::FitColumn() {
    names_dropped_ = false;
    ToolGrid* grid = nullptr;
    for (const ShownPiece& piece : shown_) {
        if (auto* found = qobject_cast<ToolGrid*>(piece.widget.data())) {
            grid = found;
        }
    }
    if (!grid) {
        return;
    }
    grid->SetNames(tool_names_);
    if (tool_names_ && MissingHeight() > 0) {
        grid->SetNames(false);
        names_dropped_ = true;
    }
    const int margins = 2 * kColumnMarginPx + (overlay_ ? 2 * kOverlayMarginPx : 0);
    grid->setFixedHeight(grid->HeightFor(std::max(1, width() - margins)));
}

QStringList ZoneFrame::OverflowPieces() const {
    QStringList ids;
    for (const ShownPiece& piece : shown_) {
        if (!piece.shown) {
            ids << piece.id;
        }
    }
    return ids;
}

int ZoneFrame::MissingHeight() const {
    return IsHorizontal(id_) ? 0 : std::max(0, WantedLength() - height());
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
