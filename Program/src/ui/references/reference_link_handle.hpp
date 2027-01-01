#pragma once

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "reference_desk.hpp"
#include "desk_pointer.hpp"
#include <QPainter>
#include <algorithm>

namespace Draw {

// Na parte do desenho ligada à referência escolhida: a etiqueta com o nome leva de lugar (dois cliques
// mudam o nome) e a alça do canto muda o tamanho.
class ReferenceLinkHandle : public DeskPointer {
public:
    static constexpr int kSidePx = 22;

    ReferenceLinkHandle(QWidget* canvas, ReferenceDesk& desk, bool resize)
        : DeskPointer(canvas), desk_(desk), resize_(resize) {
        setObjectName(resize ? QStringLiteral("referenceLinkResize") : QStringLiteral("referenceLinkMove"));
        setFixedSize(kSidePx, kSidePx);
        setCursor(resize ? Qt::SizeFDiagCursor : Qt::SizeAllCursor);
        hide();
    }

    void SetName(const QString& name) {
        name_ = fontMetrics().elidedText(name, Qt::ElideRight, kNameMaxPx);
        setFixedSize(fontMetrics().horizontalAdvance(name_) + kIconRoomPx + kPadPx, std::max(kLabelPx, fontMetrics().height() + kPadPx));
        setToolTip(UiText::tr("Arraste para a parte certa do desenho. Dois cliques: dar um nome"));
        update();
    }

protected:
    void DoubleClick(const QPointF&) override {
        if (!resize_) {
            desk_.AskName();
        }
    }
    bool Press(const QPointF& global, Qt::KeyboardModifiers) override {
        desk_.PressLink(global, resize_);
        return true;
    }
    void Move(const QPointF& global, Qt::KeyboardModifiers modifiers) override { desk_.MovePointer(global, modifiers); }
    void Release(const QPointF& global) override { desk_.ReleasePointer(global); }

    void paintEvent(QPaintEvent*) override {
        constexpr double kPad = 3;
        constexpr double kArm = 5;
        const ThemePalette& colors = Theme::Active().colors;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(colors.brand.primary_action));
        const QRectF box = resize_ ? QRectF(rect()).adjusted(kPad, kPad, -kPad, -kPad) : QRectF(rect());
        painter.drawRoundedRect(box, kPad, kPad);
        painter.setPen(QPen(QColor(colors.text.on_accent), 2));
        if (resize_) {
            const QPointF center = box.center();
            painter.drawLine(center - QPointF(kArm, kArm) / 2, center + QPointF(kArm, kArm) / 2);
            return;
        }
        // Setas de arrastar, e o nome.
        const QPointF grip(kIconRoomPx / 2.0, height() / 2.0);
        painter.drawLine(grip - QPointF(kArm, 0), grip + QPointF(kArm, 0));
        painter.drawLine(grip - QPointF(0, kArm), grip + QPointF(0, kArm));
        painter.drawText(rect().adjusted(kIconRoomPx, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, name_);
    }

private:
    static constexpr int kNameMaxPx = 160;
    static constexpr int kIconRoomPx = 24;
    static constexpr int kPadPx = 8;
    static constexpr int kLabelPx = 26;

    ReferenceDesk& desk_;
    bool resize_;
    QString name_;
};

} // namespace Draw
