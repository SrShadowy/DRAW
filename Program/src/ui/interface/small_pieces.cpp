#include "small_pieces.hpp"

#include "../brush/brush_icon_factory.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_order.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "piece_icons.hpp"
#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyleOptionComboBox>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace Draw::Zones {

namespace {

constexpr int kToolIconPx = 22;
constexpr int kMenuIconPx = 24;
constexpr int kIconCellPx = 38;
constexpr int kNamedCellWidthPx = 66;
constexpr int kNamedCellPaddingPx = 12;
constexpr int kSliderPieceWidthPx = 170;
constexpr int kComboPieceWidthPx = 122;
constexpr int kComboHeightPx = 22;
constexpr int kComboIconGapPx = 6;
constexpr int kZoomLabelWidthPx = 44;
constexpr float kPercent = 100.0f;

// Com o estilo do tema, a lista do Qt corta o nome comprido no meio da letra; aqui ele termina em "…".
class ElidedCombo : public QComboBox {
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent*) override {
        QStylePainter painter(this);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const QRect field = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this);
        const int icon_width = option.currentIcon.isNull() ? 0 : option.iconSize.width() + kComboIconGapPx;
        option.currentText = fontMetrics().elidedText(option.currentText, Qt::ElideRight, field.width() - icon_width);
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        painter.drawControl(QStyle::CE_ComboBoxLabel, option);
    }
};

QHBoxLayout* BarLayout(QWidget* host) {
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    return layout;
}

QToolButton* AddIconButton(QHBoxLayout* layout, const QString& icon, const QString& hint) {
    auto* button = new PieceButton(icon, QString(), hint, layout->parentWidget());
    layout->addWidget(button);
    return button;
}

} // namespace

QToolButton* MakeBarButton(const QString& text, const QString& hint, QWidget* parent) {
    auto* button = new QToolButton(parent);
    button->setProperty("zoneButton", true);
    button->setText(text);
    button->setToolTip(hint);
    button->setAccessibleName(text.isEmpty() ? hint : text);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    return button;
}

QWidget* MakeMenuButton(QMenuBar& menu_bar, QWidget* parent) {
    QToolButton* button = MakeBarButton(UiText::tr("Menu"), UiText::tr("Todos os menus"), parent);
    button->setObjectName(QStringLiteral("zoneMenuButton"));   // maior que os vizinhos (ver PieceStyle)
    button->setIcon(QIcon(QStringLiteral(":/icons/draw.png")));
    button->setIconSize(QSize(kMenuIconPx, kMenuIconPx));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(button);
    // Na hora de abrir: o menu Conexão e os recentes entram depois da janela montada.
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, bar = &menu_bar]() {
        menu->clear();
        menu->addActions(bar->actions());
    });
    button->setMenu(menu);
    return button;
}

QWidget* MakeUndoRedo(CanvasWidget& canvas, QWidget* parent) {
    auto* host = new QWidget(parent);
    QHBoxLayout* layout = BarLayout(host);
    QObject::connect(AddIconButton(layout, QStringLiteral("desf"), UiText::tr("Desfazer")), &QToolButton::clicked,
                     &canvas, &CanvasWidget::Undo);
    QObject::connect(AddIconButton(layout, QStringLiteral("refazer"), UiText::tr("Refazer")), &QToolButton::clicked,
                     &canvas, &CanvasWidget::Redo);
    return host;
}

namespace {

// O menu, o atalho e o botão são o mesmo comando: ligar em um acende os outros.
void AddSwitch(QHBoxLayout& layout, const ViewSwitch& item) {
    QToolButton* button = MakeBarButton(item.name, QString(), layout.parentWidget());
    button->setCheckable(true);
    layout.addWidget(button);
    const auto show = [button, action = item.action]() {
        const QString keys = action->shortcut().toString(QKeySequence::NativeText);
        button->setChecked(action->isChecked());
        button->setEnabled(action->isEnabled());
        button->setToolTip(keys.isEmpty() ? action->statusTip() : QStringLiteral("%1 (%2)").arg(action->statusTip(), keys));
    };
    QObject::connect(button, &QToolButton::clicked, item.action, &QAction::trigger);
    QObject::connect(item.action, &QAction::changed, button, show);
    show();
}

} // namespace

QWidget* MakeViewControls(CanvasWidget& canvas, const std::vector<ViewSwitch>& switches, QWidget* parent) {
    auto* host = new QWidget(parent);
    QHBoxLayout* layout = BarLayout(host);
    const auto add = [&](const QString& text, const QString& hint, void (CanvasWidget::*command)()) {
        QToolButton* button = MakeBarButton(text, hint, host);
        layout->addWidget(button);
        QObject::connect(button, &QToolButton::clicked, &canvas, command);
        return button;
    };
    add(QStringLiteral("−"), UiText::tr("Afastar"), &CanvasWidget::ZoomOut);
    QToolButton* zoom = add(QString(), UiText::tr("Zoom em 100%"), &CanvasWidget::ZoomReset);
    zoom->setMinimumWidth(kZoomLabelWidthPx);
    add(QStringLiteral("+"), UiText::tr("Aproximar"), &CanvasWidget::ZoomIn);
    QObject::connect(AddIconButton(layout, QStringLiteral("girar-esq"), UiText::tr("Girar para a esquerda")),
                     &QToolButton::clicked, &canvas, &CanvasWidget::RotateCCW);
    QToolButton* angle = add(QString(), UiText::tr("Tirar o giro"), &CanvasWidget::RotateReset);
    angle->setMinimumWidth(kZoomLabelWidthPx);
    QObject::connect(AddIconButton(layout, QStringLiteral("girar-dir"), UiText::tr("Girar para a direita")),
                     &QToolButton::clicked, &canvas, &CanvasWidget::RotateCW);
    auto* flip = new PieceButton(QStringLiteral("virar"), UiText::tr("Espelho"), UiText::tr("Espelhar a vista"), host);
    layout->addWidget(flip);
    QObject::connect(flip, &QToolButton::clicked, &canvas, &CanvasWidget::ToggleFlip);
    flip->setCheckable(true);
    for (const ViewSwitch& item : switches) {
        AddSwitch(*layout, item);
    }
    const auto show = [zoom, angle, flip](float zoom_value, float degrees, bool flipped) {
        zoom->setText(QStringLiteral("%1%").arg(std::lround(zoom_value * kPercent)));
        angle->setText(QStringLiteral("%1°").arg(std::lround(degrees)));
        flip->setChecked(flipped);
    };
    QObject::connect(&canvas, &CanvasWidget::viewportChanged, host,
                     [show](float zoom_value, float degrees, const QPointF&, const QSizeF&, bool flipped) {
                         show(zoom_value, degrees, flipped);
                     });
    show(static_cast<float>(canvas.ViewportZoom()), qRadiansToDegrees(static_cast<float>(canvas.ViewportRotation())),
         canvas.IsHorizontalFlipped());
    return host;
}

QWidget* MakeSliderMirror(const QString& title, QSlider& source, QLineEdit& value, QWidget* parent) {
    auto* host = new QWidget(parent);
    host->setFixedWidth(kSliderPieceWidthPx);
    auto* column = new QVBoxLayout(host);
    column->setContentsMargins(6, 0, 6, 0);
    column->setSpacing(0);
    auto* row = new QHBoxLayout();
    row->addWidget(new QLabel(title, host));
    row->addStretch(1);
    auto* number = new QLabel(value.text(), host);
    row->addWidget(number);
    column->addLayout(row);
    auto* slider = new QSlider(Qt::Horizontal, host);
    slider->setAccessibleName(title);
    slider->setFocusPolicy(Qt::NoFocus);
    slider->setRange(source.minimum(), source.maximum());
    slider->setValue(source.value());
    column->addWidget(slider);
    QObject::connect(slider, &QSlider::valueChanged, &source, &QSlider::setValue);
    // O painel cala o próprio deslizante quando troca de pincel; o texto dele muda sempre.
    QObject::connect(&value, &QLineEdit::textChanged, host, [slider, number, from = &source](const QString& text) {
        number->setText(text);
        const QSignalBlocker quiet(slider);
        slider->setValue(from->value());
    });
    QObject::connect(&source, &QSlider::valueChanged, slider, &QSlider::setValue);
    return host;
}

void CopyChoices(const QComboBox& source, QComboBox& mirror) {
    const QSignalBlocker quiet(mirror);
    mirror.clear();
    for (int i = 0; i < source.count(); ++i) {
        mirror.addItem(source.itemIcon(i), source.itemText(i), source.itemData(i));
    }
    mirror.setCurrentIndex(source.currentIndex());
}

QWidget* MakeComboMirror(const QString& title, QComboBox& source, QWidget* parent) {
    auto* host = new QWidget(parent);
    host->setFixedWidth(kComboPieceWidthPx);
    auto* column = new QVBoxLayout(host);
    column->setContentsMargins(6, 0, 6, 0);
    column->setSpacing(0);
    column->addStretch(1);
    column->addWidget(new QLabel(title, host));
    auto* combo = new ElidedCombo(host);
    combo->setProperty("zoneCombo", true);
    combo->setAccessibleName(title);
    combo->setFocusPolicy(Qt::NoFocus);
    CopyChoices(source, *combo);
    combo->setFixedHeight(kComboHeightPx);
    column->addWidget(combo);
    column->addStretch(1);
    QObject::connect(combo, &QComboBox::currentIndexChanged, &source, &QComboBox::setCurrentIndex);
    // Há listas do painel que só ouvem a escolha da pessoa (`activated`), e não a troca pelo programa.
    QObject::connect(combo, &QComboBox::activated, &source, [from = &source](int index) { emit from->activated(index); });
    QObject::connect(&source, &QComboBox::currentIndexChanged, combo, &QComboBox::setCurrentIndex);
    return host;
}

ToolGrid::ToolGrid(ToolPanelWidget& panel, QWidget* parent) : QWidget(parent), panel_(panel) {
    setObjectName(QStringLiteral("zoneToolGrid"));
    ToolStripWidget* strip = panel.GetToolStrip();
    for (const StripFixedTool& tool : kStripFixedTools) {
        QToolButton* button = MakeBarButton(UiText::tr(ToolCategoryShortName(tool.category)),
                                            FixedToolTooltip(tool, nullptr), this);
        button->setIcon(BrushIconFactory::GetCategoryIcon(tool.category, kToolIconPx));
        button->setIconSize(QSize(kToolIconPx, kToolIconPx));
        button->setCheckable(true);
        button->setProperty("category", static_cast<int>(tool.category));
        // O mesmo caminho do clique na barra de sempre (ToolStripWidget::OnStripButtonClicked).
        connect(button, &QToolButton::clicked, strip, [this, strip, picked = &tool]() {
            strip->SetActiveCategory(picked->category);
            emit strip->toolSelected(picked->tool);
            emit strip->categorySelected(picked->category);
            SyncActive();
        });
        buttons_.push_back(button);
    }
    connect(&panel, &ToolPanelWidget::toolChanged, this, &ToolGrid::SyncActive);
    SetNames(true);
    SyncActive();
}

void ToolGrid::SetNames(bool shown) {
    names_ = shown;
    for (QToolButton* button : buttons_) {
        button->setToolButtonStyle(shown ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
    }
    updateGeometry();
    PlaceButtons();
}

void ToolGrid::SetSingleRow(bool single_row) {
    single_row_ = single_row;
    // A coluna prende a altura (ZoneFrame::FitColumn); na barra ela volta a ser livre.
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    updateGeometry();
    PlaceButtons();
}

QSize ToolGrid::Cell() const {
    if (!names_) {
        return {kIconCellPx, kIconCellPx};
    }
    // Com a letra do tema: aumentou a letra, a casa cresce junto e o nome não é cortado.
    int widest = 0;
    for (const QToolButton* button : buttons_) {
        widest = std::max(widest, button->fontMetrics().horizontalAdvance(button->text()));
    }
    const int text_height = buttons_.empty() ? 0 : buttons_.front()->fontMetrics().height();
    return {std::max(kNamedCellWidthPx, widest + kNamedCellPaddingPx), kToolIconPx + text_height + kNamedCellPaddingPx};
}

int ToolGrid::Columns(int width) const {
    const int count = static_cast<int>(buttons_.size());
    return single_row_ ? count : std::clamp(width / Cell().width(), 1, count);
}

int ToolGrid::HeightFor(int width) const {
    const int columns = Columns(width);
    const int rows = (static_cast<int>(buttons_.size()) + columns - 1) / columns;
    return rows * Cell().height();
}

QSize ToolGrid::sizeHint() const {
    return single_row_ ? QSize(static_cast<int>(buttons_.size()) * Cell().width(), Cell().height()) : Cell();
}

QSize ToolGrid::minimumSizeHint() const {
    return sizeHint();
}

void ToolGrid::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    PlaceButtons();
}

void ToolGrid::PlaceButtons() {
    const int columns = Columns(width());
    const int cell_width = std::max(Cell().width(), single_row_ ? 0 : width() / columns);
    const int cell_height = single_row_ ? std::max(Cell().height(), height()) : Cell().height();
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const int index = static_cast<int>(i);
        buttons_[i]->setGeometry((index % columns) * cell_width, (index / columns) * cell_height,
                                 cell_width - 1, cell_height - 1);
    }
}

void ToolGrid::SyncActive() {
    const int active = static_cast<int>(panel_.GetToolStrip()->ActiveCategory());
    for (QToolButton* button : buttons_) {
        button->setChecked(button->property("category").toInt() == active);
    }
}

} // namespace Draw::Zones
