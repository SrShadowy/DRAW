#include "small_pieces.hpp"

#include "../brush/brush_icon_factory.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_order.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace Draw::Zones {

namespace {

constexpr int kBarIconPx = 16;
constexpr int kToolIconPx = 22;
constexpr int kIconCellPx = 38;
constexpr int kNamedCellWidthPx = 66;
constexpr int kNamedCellPaddingPx = 12;
constexpr int kSliderPieceWidthPx = 170;
constexpr int kZoomLabelWidthPx = 44;
constexpr float kPercent = 100.0f;

QHBoxLayout* BarLayout(QWidget* host) {
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    return layout;
}

QToolButton* AddIconButton(QHBoxLayout* layout, const QIcon& icon, const QString& hint) {
    QToolButton* button = MakeBarButton(QString(), hint, layout->parentWidget());
    button->setIcon(icon);
    button->setIconSize(QSize(kBarIconPx, kBarIconPx));
    layout->addWidget(button);
    return button;
}

// As setas são desenhadas na cor do texto: trocou o tema, desenha de novo.
class UndoRedoPiece : public QWidget {
public:
    explicit UndoRedoPiece(QWidget* parent) : QWidget(parent) {
        QHBoxLayout* layout = BarLayout(this);
        undo = AddIconButton(layout, QIcon(), UiText::tr("Desfazer"));
        redo = AddIconButton(layout, QIcon(), UiText::tr("Refazer"));
        Paint();
    }

    QToolButton* undo = nullptr;
    QToolButton* redo = nullptr;

protected:
    void changeEvent(QEvent* event) override {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::StyleChange) {
            Paint();
        }
    }

private:
    void Paint() {
        const QColor ink(Theme::Active().colors.text.primary);
        undo->setIcon(UiIcons::QuarterTurn(false, ink, kBarIconPx));
        redo->setIcon(UiIcons::QuarterTurn(true, ink, kBarIconPx));
    }
};

} // namespace

QToolButton* MakeBarButton(const QString& text, const QString& hint, QWidget* parent) {
    auto* button = new QToolButton(parent);
    button->setText(text);
    button->setToolTip(hint);
    button->setAccessibleName(text.isEmpty() ? hint : text);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    return button;
}

QWidget* MakeMenuButton(QMenuBar& menu_bar, QWidget* parent) {
    QToolButton* button = MakeBarButton(UiText::tr("Menu"), UiText::tr("Todos os menus"), parent);
    button->setIcon(QIcon(QStringLiteral(":/icons/draw.png")));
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
    auto* host = new UndoRedoPiece(parent);
    QObject::connect(host->undo, &QToolButton::clicked, &canvas, &CanvasWidget::Undo);
    QObject::connect(host->redo, &QToolButton::clicked, &canvas, &CanvasWidget::Redo);
    return host;
}

QWidget* MakeViewControls(CanvasWidget& canvas, QWidget* parent) {
    auto* host = new QWidget(parent);
    QHBoxLayout* layout = BarLayout(host);
    const auto add = [&](const QString& text, const QString& hint, void (CanvasWidget::*command)()) {
        QToolButton* button = MakeBarButton(text, hint, host);
        layout->addWidget(button);
        QObject::connect(button, &QToolButton::clicked, &canvas, command);
        return button;
    };
    add(QStringLiteral("−"), UiText::tr("Afastar"), &CanvasWidget::ZoomOut);
    QToolButton* zoom = add(QString(), UiText::tr("Ajustar à tela"), &CanvasWidget::ZoomReset);
    zoom->setMinimumWidth(kZoomLabelWidthPx);
    add(QStringLiteral("+"), UiText::tr("Aproximar"), &CanvasWidget::ZoomIn);
    add(QStringLiteral("↺"), UiText::tr("Girar para a esquerda"), &CanvasWidget::RotateCCW);
    QToolButton* angle = add(QString(), UiText::tr("Tirar o giro"), &CanvasWidget::RotateReset);
    angle->setMinimumWidth(kZoomLabelWidthPx);
    add(QStringLiteral("↻"), UiText::tr("Girar para a direita"), &CanvasWidget::RotateCW);
    QToolButton* flip = add(UiText::tr("Espelho"), UiText::tr("Espelhar a vista"), &CanvasWidget::ToggleFlip);
    flip->setCheckable(true);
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
