#include "panel_mover.hpp"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "live_shell.hpp"
#include "tab_drop.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>

namespace Draw::Zones {

namespace {

constexpr int kSlotAlpha = 45;
constexpr int kAimedAlpha = 90;
constexpr int kGhostAlpha = 210;
constexpr double kRoundPx = 8.0;
constexpr int kTagPaddingPx = 8;
constexpr QPoint kTagBelowPointer(12, 22);   // correndo pelas abas, a etiqueta não cobre os nomes

QColor Faded(QColor color, int alpha) {
    color.setAlpha(alpha);
    return color;
}

} // namespace

// A película por cima de tudo enquanto se arrasta. Não recebe toque: só desenha.
class DropOverlay : public QWidget {
public:
    explicit DropOverlay(QWidget* parent) : QWidget(parent) {
        setObjectName(QStringLiteral("dropOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setStyleSheet(QStringLiteral("background: transparent;"));   // o tema pinta todo QWidget
        setGeometry(parent->rect());
    }

    void Show(const ZoneRects& vacant, const DropTarget& target, const QRect& ghost, const QString& name) {
        vacant_ = vacant;
        target_ = target;
        ghost_ = ghost;
        name_ = name;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const ThemePalette& colors = Theme::Active().colors;
        const QColor accent(colors.brand.primary_action);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(accent, 1, Qt::DashLine));
        painter.setBrush(Faded(accent, kSlotAlpha));
        for (const QRect& slot : vacant_) {
            if (!slot.isEmpty()) {
                painter.drawRoundedRect(slot, kRoundPx, kRoundPx);
            }
        }
        if (target_.tab_row) {
            // A linha entre as abas é da fileira; aqui só a etiqueta.
        } else if (target_.kind != DropTarget::Kind::None) {
            painter.setPen(QPen(accent, 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(target_.area.adjusted(1, 1, -1, -1));
            const bool line = std::min(target_.mark.width(), target_.mark.height()) < kRoundPx;
            painter.fillRect(target_.mark, line ? accent : Faded(accent, kAimedAlpha));
        } else {
            painter.setPen(QPen(accent, 2));
            painter.setBrush(Faded(QColor(colors.surface.window), kGhostAlpha));
            painter.drawRoundedRect(ghost_, kRoundPx, kRoundPx);
        }
        const bool joins = target_.kind == DropTarget::Kind::Tab ||
                           (target_.kind == DropTarget::Kind::Color && !target_.tab_row);
        const QString text = joins ? UiText::tr("%1: juntar em aba").arg(name_)
                             : target_.kind == DropTarget::Kind::None ? UiText::tr("%1: deixar solto").arg(name_)
                                                                      : name_;
        QRect tag(ghost_.topLeft(), QSize(painter.fontMetrics().horizontalAdvance(text) + 2 * kTagPaddingPx,
                                          painter.fontMetrics().height() + kTagPaddingPx));
        tag.moveLeft(std::clamp(tag.left(), 0, std::max(0, width() - tag.width())));
        tag.moveTop(std::clamp(tag.top(), 0, std::max(0, height() - tag.height())));
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(tag, kRoundPx / 2, kRoundPx / 2);
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, text);
    }

private:
    ZoneRects vacant_{};
    DropTarget target_;
    QRect ghost_;
    QString name_;
};

PanelMover::PanelMover(LiveShell& shell) : QObject(&shell), shell_(shell) {}

void PanelMover::Watch(QWidget* grip, std::function<QStringList(const QPoint&)> pieces) {
    if (!grips_.contains(grip)) {
        connect(grip, &QObject::destroyed, this, [this](QObject* gone) { grips_.remove(gone); });
        grip->installEventFilter(this);
    }
    grips_[grip] = std::move(pieces);
}

bool PanelMover::eventFilter(QObject* watched, QEvent* event) {
    if (IsMoving() && (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)) {
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            Cancel();
            event->accept();
            return true;
        }
    }
    if (IsMoving() && event->type() == QEvent::ApplicationDeactivate) {
        Cancel();   // outro programa veio para a frente: o soltar pode nunca chegar
    }
    if (grips_.contains(watched)) {
        return HandleGrip(*static_cast<QWidget*>(watched), *event);
    }
    return QObject::eventFilter(watched, event);
}

bool PanelMover::HandleGrip(QWidget& grip, QEvent& event) {
    if (event.type() != QEvent::MouseButtonPress && event.type() != QEvent::MouseMove &&
        event.type() != QEvent::MouseButtonRelease) {
        return false;
    }
    const auto& mouse = static_cast<QMouseEvent&>(event);
    const QPoint pos = shell_.mapFromGlobal(mouse.globalPosition().toPoint());
    const bool other_button = event.type() != QEvent::MouseMove && mouse.button() != Qt::LeftButton;
    if (IsMoving() && other_button) {
        return true;   // outro botão no meio do arrasto não solta nem começa nada
    }
    if (event.type() == QEvent::MouseButtonPress) {
        pieces_ = mouse.button() == Qt::LeftButton ? grips_[&grip](mouse.position().toPoint()) : QStringList();
        pressed_grip_ = pieces_.isEmpty() ? nullptr : &grip;
        pressed_at_ = pos;
        return false;   // o clique simples continua sendo do botão
    }
    if (pressed_grip_ != &grip) {
        return false;
    }
    if (event.type() == QEvent::MouseMove) {
        if (!mouse.buttons().testFlag(Qt::LeftButton)) {
            Cancel();   // o soltar se perdeu (outra janela o levou)
            return false;
        }
        if (!IsMoving() && (pos - pressed_at_).manhattanLength() >= QApplication::startDragDistance()) {
            Begin(pos);
        }
        if (IsMoving()) {
            Update(pos);
        }
        return IsMoving();
    }
    const bool moved = IsMoving();
    if (moved) {
        Finish(pos);
    }
    pressed_grip_ = nullptr;
    return moved;
}

void PanelMover::Begin(const QPoint& pos) {
    if (auto* button = qobject_cast<QAbstractButton*>(pressed_grip_.data())) {
        button->setDown(false);
    }
    const QRect from = shell_.PanelsRect(pieces_);
    size_ = from.size();
    // Do lugar em que se pegou; se o painel era só um botão, pega pelo alto.
    hold_ = from.contains(pressed_at_) ? pressed_at_ - from.topLeft() : QPoint(size_.width() / 2, kTagPaddingPx);
    shell_.SetMoving(true);
    vacant_ = VacantSlots(shell_);
    // Painel solto numa barra vazia criaria uma barra só com um botão: só as colunas vagas recebem.
    for (const ZoneId id : kAllZones) {
        if (IsHorizontal(id)) {
            vacant_[static_cast<size_t>(id)] = QRect();
        }
    }
    overlay_ = new DropOverlay(&shell_);
    overlay_->show();
    overlay_->raise();
    qApp->installEventFilter(this);   // o Esc chega onde estiver o foco
    Update(pos);
}

QRect PanelMover::GhostAt(const QPoint& pos) const {
    return {pos - hold_, size_};
}

void PanelMover::Update(const QPoint& pos) {
    target_ = AimAtTabs(shell_, *pressed_grip_, pieces_, pos, FindDropTarget(shell_, vacant_, pos));
    ShowTabLine();
    if (!target_.tab_row && pieces_.contains(target_.neighbour)) {
        target_.mark = target_.area;   // em cima dele mesmo: fica onde está
    }
    QStringList names;
    for (const QString& id : pieces_) {
        names << UiText::tr(FindPiece(id)->name);
    }
    const QRect ghost = target_.tab_row ? QRect(pos + kTagBelowPointer, size_) : GhostAt(pos);
    overlay_->setVisible(!target_.tab_row || target_.tab_row->window() == shell_.window());
    overlay_->Show(vacant_, target_, ghost, names.join(QStringLiteral(", ")));
}

void PanelMover::ShowTabLine() {
    const bool wanted = target_.tab_row && !pieces_.contains(target_.neighbour);
    if (tab_line_ && (!wanted || tab_line_->parentWidget() != target_.tab_row)) {
        delete tab_line_;
    }
    if (!wanted) {
        return;
    }
    if (!tab_line_) {
        tab_line_ = new QWidget(target_.tab_row);
        tab_line_->setObjectName(QStringLiteral("tabDropLine"));
        tab_line_->setAttribute(Qt::WA_TransparentForMouseEvents);
        tab_line_->setAttribute(Qt::WA_StyledBackground);
        tab_line_->setStyleSheet(QStringLiteral("background: %1;").arg(Theme::Active().colors.brand.primary_action));
    }
    tab_line_->setGeometry(target_.mark);
    tab_line_->show();
    tab_line_->raise();
}

void PanelMover::Finish(const QPoint& pos) {
    Update(pos);
    const DropTarget target = target_;
    const QStringList pieces = pieces_;
    const QRect ghost = GhostAt(pos);
    const bool outside = !shell_.window()->rect().contains(shell_.mapTo(shell_.window(), pos));
    Cancel();
    // Na volta do laço: a mudança desmonta o próprio botão que está sendo solto.
    QTimer::singleShot(0, &shell_, [&shell = shell_, target, pieces, ghost, outside]() {
        if (target.kind != DropTarget::Kind::None) {
            shell.DropPanels(pieces, target);
        } else {
            shell.FloatPanels(pieces, outside ? QRect(shell.mapToGlobal(ghost.topLeft()), ghost.size()) : ghost, outside);
        }
    });
}

void PanelMover::Cancel() {
    pressed_grip_ = nullptr;
    if (!IsMoving()) {
        return;
    }
    qApp->removeEventFilter(this);
    overlay_->hide();
    overlay_->deleteLater();
    overlay_ = nullptr;
    delete tab_line_;
    shell_.SetMoving(false);
}

} // namespace Draw::Zones
