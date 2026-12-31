#include "panel_box.hpp"

#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "interface_spec.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include <QEvent>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kNameGapPx = 2;
constexpr int kDetachIconPx = 12;
constexpr int kPinIconPx = 16;
constexpr int kMinTabPx = 36;   // coluna estreita com várias abas: o nome corta, a coluna não alarga
// Fica no painel: ele passa de caixa em caixa, e a aba que estava aberta continua aberta.
constexpr char kActiveProperty[] = "zoneTabActive";

QString HeaderStyle() {
    const ThemeSpec& theme = Theme::Active();
    const auto& c = theme.colors;
    return QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: %1px; padding: 3px 6px; color: %2; }"
        "QToolButton[panelName=\"true\"] { font-weight: bold; }"
        "QToolButton:hover { background: %3; }"
        "QToolButton:checked { background: %4; color: %5; }")
        .arg(QString::number(theme.metrics.shape.radius_lg_px), c.text.primary, c.surface.control_hover,
             c.brand.primary_soft_bg, c.brand.primary_soft_text);
}

} // namespace

PanelBox::PanelBox(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("panelBox"));
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(kNameGapPx);
    header_ = new QWidget(this);
    auto* row = new QHBoxLayout(header_);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(kNameGapPx);
    names_ = new QHBoxLayout();
    names_->setSpacing(kNameGapPx);
    row->addLayout(names_);
    row->addStretch(1);
    detach_ = MakeBarButton(QString(), UiText::tr("Soltar: vira uma janelinha que se move"), header_);
    detach_->setObjectName(QStringLiteral("panelDetach"));
    detach_->setIcon(UiIcons::Detach(kDetachIconPx));
    connect(detach_, &QToolButton::clicked, this, [this]() { emit floatRequested(Current()); });
    row->addWidget(detach_);
    close_ = MakeBarButton(QString(), UiText::tr("Fechar (volta pelo menu Visualização, em Painéis)"), header_);
    close_->setObjectName(QStringLiteral("panelClose"));
    close_->setIcon(UiIcons::Close(kDetachIconPx));
    connect(close_, &QToolButton::clicked, this, [this]() { emit closeRequested(Current()); });
    row->addWidget(close_);
    pin_ = MakeBarButton(QString(), QString(), header_);
    pin_->setObjectName(QStringLiteral("panelPin"));
    pin_->setCheckable(true);
    pin_->hide();
    connect(pin_, &QToolButton::clicked, this, &PanelBox::pinToggled);
    row->addWidget(pin_);
    column->addWidget(header_);
    pages_ = new QStackedWidget(this);
    column->addWidget(pages_, 1);
    ApplyStyle();
}

void PanelBox::AddPanel(const QString& id, QWidget* content) {
    const QString name = UiText::tr(FindPiece(id)->name);
    QToolButton* button = MakeBarButton(name, UiText::tr("Arraste para mudar de lugar: %1").arg(name), header_);
    button->setObjectName(QStringLiteral("panelName_") + id);
    button->setProperty("panelName", true);
    button->setCursor(Qt::OpenHandCursor);
    button->setMinimumWidth(kMinTabPx);
    button->setContextMenuPolicy(Qt::CustomContextMenu);
    names_->addWidget(button);
    pages_->addWidget(content);
    tabs_.push_back({id, button, content});
    connect(button, &QToolButton::clicked, this, [this, content]() { Select(pages_->indexOf(content)); });
    connect(button, &QWidget::customContextMenuRequested, this, [this, id, button](const QPoint& pos) {
        emit menuRequested(id, button->mapToGlobal(pos));
    });
    emit gripMade(button, id);
    int active = 0;
    for (size_t i = 0; i < tabs_.size(); ++i) {
        tabs_[i].button->setCheckable(tabs_.size() > 1);
        active = tabs_[i].content->property(kActiveProperty).toBool() ? static_cast<int>(i) : active;
    }
    pages_->setCurrentIndex(active);
    for (size_t i = 0; i < tabs_.size(); ++i) {
        tabs_[i].button->setChecked(static_cast<int>(i) == active);
    }
}

void PanelBox::Select(int index) {
    pages_->setCurrentIndex(index);
    for (size_t i = 0; i < tabs_.size(); ++i) {
        const bool active = static_cast<int>(i) == index;
        tabs_[i].button->setChecked(active);
        tabs_[i].content->setProperty(kActiveProperty, active);
    }
}

void PanelBox::SetPin(PinState state, const QString& hint) {
    pin_->setVisible(state != PinState::None);
    pin_->setChecked(state == PinState::Held);
    pin_->setToolTip(hint);
    pin_->setAccessibleName(hint);
    PaintPin();
}

void PanelBox::PaintPin() {
    const auto& c = Theme::Active().colors;
    const QColor ink(pin_->isChecked() ? c.brand.primary_soft_text : c.text.primary);
    pin_->setIcon(PieceIcon(QStringLiteral("alfinete"), ink, kPinIconPx));
}

QStringList PanelBox::Panels() const {
    QStringList ids;
    for (const Tab& tab : tabs_) {
        ids << tab.id;
    }
    return ids;
}

TabRects PanelBox::NameRects() const {
    TabRects rects;
    for (const Tab& tab : tabs_) {
        rects.emplace_back(tab.id, QRect(tab.button->mapTo(header_, QPoint(0, 0)), tab.button->size()));
    }
    return rects;
}

QString PanelBox::Current() const {
    const auto found = std::find_if(tabs_.begin(), tabs_.end(), [this](const Tab& tab) {
        return tab.content == pages_->currentWidget();
    });
    return found == tabs_.end() ? QString() : found->id;
}

void PanelBox::ApplyStyle() {
    const QString style = HeaderStyle();
    if (header_->styleSheet() != style) {
        header_->setStyleSheet(style);
        detach_->setIcon(UiIcons::Detach(kDetachIconPx));
        close_->setIcon(UiIcons::Close(kDetachIconPx));
        PaintPin();
    }
}

void PanelBox::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange && header_) {
        ApplyStyle();
    }
}

} // namespace Draw::Zones
