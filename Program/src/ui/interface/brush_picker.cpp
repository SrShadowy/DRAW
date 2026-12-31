#include "brush_picker.hpp"

#include "../brush/brush_palette_filter.hpp"
#include "../brush/brush_palette_widget.hpp"
#include "../brush/brush_sample.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "brush_adjust.hpp"
#include "small_pieces.hpp"
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw::Zones {

namespace {

constexpr int kColumns = 2;
constexpr QSize kCardSize(152, 58);
constexpr QSize kSampleSize(132, 30);
constexpr int kCardPaddingPx = 9;
constexpr int kNameHeightPx = 18;
constexpr int kCardRadiusPx = 8;
constexpr int kStarPx = 14;
constexpr double kStarLinePx = 1.3;
constexpr int kStarTips = 5;
constexpr double kStarInnerShare = 0.42;
constexpr int kGapPx = 6;
constexpr int kPaddingPx = 10;
constexpr int kSpacingPx = 6;
constexpr int kListHeightPx = 212;   // três linhas e a ponta da quarta: dá para ver que rola
constexpr int kScrollBarRoomPx = 14;
constexpr int kTagWidthPx = 124;

QString PickerStyle() {
    const auto& c = Theme::Active().colors;
    return QStringLiteral(
        "#brushPicker { background: %1; border: 1px solid %2; }"
        "#brushPickerList, #brushPickerGrid { background: transparent; border: none; }"
        "QToolButton[zoneButton=\"true\"] { background: %3; color: %4; border: none; border-radius: %6px; padding: 7px; }"
        "QToolButton[zoneButton=\"true\"]:hover { background: %5; }"
        "#brushAdjustSample { background: %3; border-radius: %6px; }"
        "#brushAdjustHint { color: %7; }")
        .arg(c.surface.window, c.border.standard, c.surface.control, c.text.primary, c.surface.control_hover,
             QString::number(kCardRadiusPx), c.text.secondary);
}

QPolygonF StarShape(const QRectF& box) {
    QPolygonF star;
    const double radius = box.width() / 2;
    for (int i = 0; i < 2 * kStarTips; ++i) {
        const double reach = i % 2 ? radius * kStarInnerShare : radius;
        const double angle = i * std::numbers::pi / kStarTips;
        star << box.center() + QPointF(std::sin(angle), -std::cos(angle)) * reach;
    }
    return star;
}

} // namespace

BrushCard::BrushCard(const BrushCellWidget::Content& content, bool favorite, QWidget* parent)
    : QToolButton(parent), content_(content), favorite_(favorite) {
    setFixedSize(kCardSize);
    setCheckable(true);
    setAccessibleName(content.display_name);
    setToolTip(content.tooltip.isEmpty() ? content.display_name : content.tooltip);
    setAutoRaise(true);   // repinta quando o ponteiro entra e sai
}

void BrushCard::SetSample(const QPixmap& sample) {
    sample_ = sample;
    waiting_ = false;
    update();
}

void BrushCard::ShowIcon() {
    waiting_ = false;
    update();
}

QRect BrushCard::StarRect() const {
    return content_.preset_id.isEmpty() ? QRect()
                                        : QRect(width() - kCardPaddingPx - kStarPx, kCardPaddingPx - 2, kStarPx, kStarPx);
}

void BrushCard::mouseReleaseEvent(QMouseEvent* event) {
    const QPoint at = event->position().toPoint();
    const bool on_star = StarRect().adjusted(-kSpacingPx, -kSpacingPx, kSpacingPx, kSpacingPx).contains(at);
    if (event->button() == Qt::LeftButton && isDown() && on_star) {
        setDown(false);
        favorite_ = !favorite_;
        update();
        emit favoriteChanged(favorite_);
        return;
    }
    const bool pressed = isDown() && rect().contains(at);
    QToolButton::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton && pressed) {
        emit chosen();
    }
}

void BrushCard::paintEvent(QPaintEvent*) {
    const auto& c = Theme::Active().colors;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (isChecked() || underMouse()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(isChecked() ? c.brand.primary_soft_bg : c.surface.control));
        painter.drawRoundedRect(rect(), kCardRadiusPx, kCardRadiusPx);
    }
    const QRect star = StarRect();
    const int name_width = width() - 2 * kCardPaddingPx - (star.isEmpty() ? 0 : kStarPx + kSpacingPx);
    painter.setPen(QColor(isChecked() ? c.brand.primary_soft_text : c.text.primary));
    painter.drawText(QRect(kCardPaddingPx, kCardPaddingPx - 4, name_width, kNameHeightPx), Qt::AlignLeft | Qt::AlignVCenter,
                     fontMetrics().elidedText(content_.display_name, Qt::ElideRight, name_width));
    if (!star.isEmpty()) {
        const QColor ink(favorite_ ? c.brand.primary : c.text.secondary);
        painter.setPen(QPen(ink, kStarLinePx));
        painter.setBrush(favorite_ ? QBrush(ink) : Qt::NoBrush);
        painter.drawPolygon(StarShape(star));
    }
    const QRect place(QPoint(kCardPaddingPx, height() - kSampleSize.height() - 3), kSampleSize);
    if (!sample_.isNull()) {
        painter.drawPixmap(place.topLeft(), sample_);
    } else if (!waiting_) {
        content_.icon.paint(&painter, place, Qt::AlignLeft | Qt::AlignVCenter);
    }
}

BrushPicker::BrushPicker(ToolPanelWidget& panel, QWidget* parent) : QFrame(parent, Qt::Popup), panel_(panel) {
    setObjectName(QStringLiteral("brushPicker"));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_NoMouseReplay);   // o clique que fecha não reabre pelo botão embaixo dele
    setStyleSheet(PickerStyle());
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(kPaddingPx, kPaddingPx, kPaddingPx, kPaddingPx);
    column->setSpacing(kPaddingPx);
    MakeFilters(*column);
    MakeGrid(*column);
    if (panel.StrokeParamsOf(panel.BrushPalette().ActiveBrush())) {
        column->addWidget(new BrushAdjust(panel, this));   // a Mão e outras não têm traço para ajustar
    }
    MakeButtons(*column);
    sampler_.setInterval(0);
    connect(&sampler_, &QTimer::timeout, this, &BrushPicker::DrawNextSample);
    Fill();
}

void BrushPicker::OpenUnder(const QWidget& anchor) {
    adjustSize();
    const QWidget* window = anchor.window();
    const int furthest = std::max(0, window->width() - width() - kGapPx);
    const int x = std::min(anchor.mapTo(window, QPoint(0, 0)).x(), furthest);
    const int y = anchor.mapTo(window, QPoint(0, anchor.height())).y() + kGapPx;
    move(window->mapToGlobal(QPoint(x, y)));
    show();
    search_->setFocus();
}

void BrushPicker::MakeFilters(QLayout& layout) {
    auto* row = new QHBoxLayout();
    row->setSpacing(kSpacingPx);
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(UiText::tr("Pincel ou tag"));
    search_->setClearButtonEnabled(true);
    tag_ = new QComboBox(this);
    tag_->setFixedWidth(kTagWidthPx);
    tag_->addItem(UiText::tr("Todas as tags"), QString());
    for (const QString& tag : AllBrushTags()) {
        tag_->addItem(UiText::FromEngine(tag.toStdString()), tag);
    }
    row->addWidget(search_, 1);
    row->addWidget(tag_);
    static_cast<QVBoxLayout&>(layout).addLayout(row);
    connect(search_, &QLineEdit::textChanged, this, &BrushPicker::Fill);
    connect(tag_, &QComboBox::currentIndexChanged, this, &BrushPicker::Fill);
}

void BrushPicker::MakeGrid(QLayout& layout) {
    auto* list = new QScrollArea(this);
    list->setObjectName(QStringLiteral("brushPickerList"));
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setWidgetResizable(true);
    list->setFixedSize(kColumns * kCardSize.width() + kSpacingPx + kScrollBarRoomPx, kListHeightPx);
    grid_host_ = new QWidget(list);
    grid_host_->setObjectName(QStringLiteral("brushPickerGrid"));
    auto* column = new QVBoxLayout(grid_host_);
    column->setContentsMargins(0, 0, 0, 0);
    grid_ = new QGridLayout();
    grid_->setSpacing(kSpacingPx);
    grid_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    column->addLayout(grid_);
    empty_ = new QLabel(UiText::tr("Nenhum pincel com esse nome."), grid_host_);
    column->addWidget(empty_);
    column->addStretch(1);
    list->setWidget(grid_host_);
    layout.addWidget(list);
}

void BrushPicker::MakeButtons(QLayout& layout) {
    auto* row = new QHBoxLayout();
    row->setSpacing(kSpacingPx);
    const auto add = [this, row](const QString& text, const QString& hint, const QString& name) {
        QToolButton* button = MakeBarButton(text, hint, this);
        button->setObjectName(name);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row->addWidget(button);
        return button;
    };
    QToolButton* more = add(UiText::tr("Mais ajustes"), UiText::tr("Abre os ajustes do pincel em uso"), QStringLiteral("brushPickerAdvanced"));
    connect(more, &QToolButton::clicked, this, [this]() {
        emit advancedRequested();
        close();
    });
    const std::string preset = panel_.ActivePresetId();
    if (!preset.empty()) {   // as ferramentas fixas não têm editor
        QToolButton* editor = add(UiText::tr("Editor de pincel"), UiText::tr("Abre o pincel em uso no editor"), QStringLiteral("brushPickerEditor"));
        connect(editor, &QToolButton::clicked, this, [this, preset]() {
            // Depois de fechar: o editor segura a janela até a pessoa terminar.
            QTimer::singleShot(0, &panel_, [panel = &panel_, preset]() { panel->BrushPalette().EditPresetById(preset); });
            close();
        });
    }
    static_cast<QVBoxLayout&>(layout).addLayout(row);
}

void BrushPicker::Fill() {
    for (BrushCard* card : cards_) {
        grid_->removeWidget(card);
        card->hide();
        card->deleteLater();
    }
    cards_.clear();
    const QString tag = tag_->currentData().toString();
    const QString needle = BrushSearchFold(search_->text()).trimmed();
    for (const BrushCellWidget::Content& content : panel_.BrushPalette().TopicBrushes(search_->text(), tag)) {
        // A paleta sempre mostra as ferramentas fixas; aqui a busca vale para elas também.
        const bool fixed = content.preset_idx < 0;
        if (!fixed || (tag.isEmpty() && BrushSearchFold(content.display_name).contains(needle))) {
            AddCard(content);
        }
    }
    empty_->setVisible(cards_.empty());
    sampler_.start();
}

void BrushPicker::AddCard(const BrushCellWidget::Content& content) {
    const BrushPaletteWidget& palette = panel_.BrushPalette();
    const std::vector<QString>& favorites = panel_.GetToolStrip()->Favorites();
    const bool favorite = std::find(favorites.begin(), favorites.end(), content.preset_id) != favorites.end();
    auto* card = new BrushCard(content, favorite, grid_host_);
    card->setChecked(content.preset_idx >= 0 ? content.preset_idx == palette.ActivePresetIdx()
                                             : palette.ActivePresetIdx() < 0 && content.tool_id == palette.ActiveToolId());
    const int position = static_cast<int>(cards_.size());
    grid_->addWidget(card, position / kColumns, position % kColumns);
    card->show();
    cards_.push_back(card);
    connect(card, &BrushCard::chosen, this, [this, tool = content.tool_id, preset = content.preset_idx]() {
        close();
        panel_.BrushPalette().ChooseBrush(tool, preset);
    });
    connect(card, &BrushCard::favoriteChanged, this, [this, id = content.preset_id](bool on) {
        on ? panel_.GetToolStrip()->PlaceFavorite(id, -1) : panel_.GetToolStrip()->RemoveFavorite(id);
    });
}

void BrushPicker::DrawNextSample() {
    const auto next = std::find_if(cards_.begin(), cards_.end(), [](const BrushCard* card) { return card->IsWaiting(); });
    if (next == cards_.end()) {
        sampler_.stop();
        return;
    }
    const BrushCellWidget::Content& brush = (*next)->Brush();
    const QString key = brush.preset_id.isEmpty() ? QString::number(static_cast<int>(brush.tool_id)) : brush.preset_id;
    if (!samples_.contains(key)) {
        const std::optional<BrushParams> params = panel_.StrokeParamsOf(brush);
        if (!params) {
            (*next)->ShowIcon();
            return;
        }
        const QColor ink(Theme::Active().colors.text.primary);
        samples_[key] = BrushSample(*params, kSampleSize, ink, devicePixelRatioF());
    }
    (*next)->SetSample(samples_[key]);
}

} // namespace Draw::Zones
