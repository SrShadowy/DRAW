#include "float_frame.hpp"
#include "../common/border_rect.hpp"

#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "panel_stack.hpp"
#include "piece_bank.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QPainter>
#include <QSizeGrip>
#include <QToolButton>
#include <QVBoxLayout>

namespace Draw::Zones {

namespace {

constexpr int kMarginPx = 6;
constexpr int kBarHeightPx = 22;
constexpr int kBarButtonPx = 20;
constexpr int kBarIconPx = 12;
constexpr int kHandleWidthPx = 36;
constexpr int kHandleHeightPx = 4;
constexpr int kRadiusPx = 10;
constexpr int kSettleMs = 250;
constexpr QSize kMinSize(200, 140);

// A barra de pegar: um tracinho no meio, sem repetir o nome que cada painel já mostra.
class GripBar : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(Theme::Active().colors.text.muted));
        const QRectF handle((width() - kHandleWidthPx) / 2.0, (height() - kHandleHeightPx) / 2.0,
                            kHandleWidthPx, kHandleHeightPx);
        painter.drawRoundedRect(handle, kHandleHeightPx / 2.0, kHandleHeightPx / 2.0);
    }
};

} // namespace

FloatFrame::FloatFrame(PieceBank& bank, bool own_window, QWidget* parent)
    // SubWindow: sem isto o canto de esticar mexeria na janela inteira do DRAW.
    : QFrame(parent, own_window ? Qt::Tool : Qt::SubWindow), bank_(bank), own_window_(own_window) {
    setObjectName(QStringLiteral("floatFrame"));
    if (!own_window) {   // quem pinta é o paintEvent, senão os cantos saem quadrados
        setStyleSheet(QStringLiteral("#floatFrame { background: transparent; border: none; }"));
    }
    setMinimumSize(kMinSize);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(kMarginPx, own_window ? kMarginPx : 0, kMarginPx, 0);
    outer->setSpacing(0);
    if (!own_window) {
        outer->addWidget(MakeBar());
    }
    content_ = new QWidget(this);
    column_ = new QVBoxLayout(content_);
    column_->setContentsMargins(0, 0, 0, 0);
    column_->setSpacing(0);
    outer->addWidget(content_, 1);
    auto* corner = new QSizeGrip(this);
    outer->addWidget(corner, 0, Qt::AlignRight);
    stack_ = new PanelStack(*column_, *content_, false, this);
    connect(stack_, &PanelStack::gripMade, this, &FloatFrame::gripMade);
    connect(stack_, &PanelStack::floatRequested, this, &FloatFrame::floatRequested);
    connect(stack_, &PanelStack::closeRequested, this, &FloatFrame::closeRequested);
    connect(stack_, &PanelStack::menuRequested, this, &FloatFrame::menuRequested);
    connect(stack_, &PanelStack::heightsChanged, this, &FloatFrame::heightsChanged);
    settled_.setSingleShot(true);
    settled_.setInterval(kSettleMs);
    connect(&settled_, &QTimer::timeout, this, [this]() {
        if (geometry() != known_) {
            known_ = geometry();
            emit placeChanged(known_);
        }
    });
}

QWidget* FloatFrame::MakeBar() {
    auto* bar = new GripBar(this);
    bar->setObjectName(QStringLiteral("floatBar"));
    bar->setFixedHeight(kBarHeightPx);
    bar->setStyleSheet(QStringLiteral("#floatBar { background: transparent; }"));   // deixa os cantos redondos
    bar->setCursor(Qt::OpenHandCursor);
    bar->setToolTip(UiText::tr("Arraste para mover a janelinha toda"));
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addStretch(1);
    const auto add = [bar, row](const QIcon& icon, const QString& hint, const char* name) {
        QToolButton* button = MakeBarButton(QString(), hint, bar);
        button->setObjectName(QLatin1String(name));
        button->setIcon(icon);
        button->setIconSize(QSize(kBarIconPx, kBarIconPx));
        button->setFixedSize(kBarButtonPx, kBarButtonPx);
        button->setCursor(Qt::ArrowCursor);
        row->addWidget(button);
        return button;
    };
    connect(add(UiIcons::Detach(kBarIconPx), UiText::tr("Abrir numa janela separada (dá para levar a outro monitor)"),
                "floatOwnWindow"), &QToolButton::clicked, this, &FloatFrame::windowToggled);
    connect(add(PieceIcon(QStringLiteral("tirar"), QColor(Theme::Active().colors.text.primary), kBarIconPx),
                UiText::tr("Fechar: os painéis voltam para o lugar deles"), "floatReturn"),
            &QToolButton::clicked, this, &FloatFrame::returnRequested);
    return bar;
}

void FloatFrame::SetContents(const FloatingGroup& group, const InterfaceSpec& spec) {
    Clear();
    QStringList names;
    for (const QString& id : group.pieces) {
        QWidget* widget = bank_.Take(id);
        if (!widget) {
            continue;
        }
        borrowed_.push_back(widget);
        QWidget* box = stack_->Add(id, widget, spec);
        const bool tabbed = !shown_.empty() && shown_.back().widget == box;
        shown_.push_back({id, box, false, true, tabbed});
        names << UiText::tr(FindPiece(id)->name);
    }
    if (!own_window_ && shown_.size() == 1) {   // já está solto e sozinho: o botão não faria nada
        shown_.front().widget->findChild<QWidget*>(QStringLiteral("panelDetach"))->hide();
    }
    setWindowTitle(names.join(QStringLiteral(", ")));
}

void FloatFrame::Clear() {
    for (const QPointer<QWidget>& widget : borrowed_) {
        // Quem levou o painel para outro lugar já é o dono dele.
        if (widget && isAncestorOf(widget)) {
            bank_.Park(widget);
        }
    }
    borrowed_.clear();
    shown_.clear();
    stack_->Clear();
    while (QLayoutItem* item = column_->takeAt(0)) {
        if (item->widget()) {
            item->widget()->hide();
            item->widget()->deleteLater();
        }
        delete item;
    }
}

QStringList FloatFrame::Ids() const {
    QStringList ids;
    for (const ZoneFrame::ShownPiece& piece : shown_) {
        ids << piece.id;
    }
    return ids;
}

void FloatFrame::PlaceAt(const QRect& rect) {
    known_ = rect;
    setGeometry(rect);
}

void FloatFrame::PlaceMaybeChanged() {
    // Compara o lugar: a janela que nasce escondida só recebe estes avisos ao aparecer.
    if (isVisible() && geometry() != known_) {
        settled_.start();
    }
}

void FloatFrame::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    PlaceMaybeChanged();
}

void FloatFrame::moveEvent(QMoveEvent* event) {
    QFrame::moveEvent(event);
    PlaceMaybeChanged();
}

void FloatFrame::closeEvent(QCloseEvent* event) {
    QFrame::closeEvent(event);
    if (event->spontaneous()) {   // o × da janela, e não o DRAW fechando
        emit returnRequested();
    }
}

void FloatFrame::paintEvent(QPaintEvent*) {
    const ThemePalette& colors = Theme::Active().colors;
    QPainter painter(this);
    if (own_window_) {
        painter.fillRect(rect(), QColor(colors.surface.window));
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(colors.surface.window));
    painter.setPen(QColor(colors.border.standard));
    painter.drawRoundedRect(BorderRect(rect()), kRadiusPx, kRadiusPx);
}

} // namespace Draw::Zones
