#include "menu_finish.hpp"

#include "../theme/fields/menu_field.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QAction>
#include <QEvent>
#include <QMenu>
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr char kFinishName[] = "menuFinish";
constexpr int kEraseSparePx = 6;   // a letra do Qt começa um pouco antes da coluna

QString KeysOf(const QAction& action) {
    const bool plain = action.isVisible() && !action.isSeparator() && !action.menu();
    return plain ? action.shortcut().toString(QKeySequence::NativeText) : QString();
}

class MenuFinish : public QObject {
public:
    explicit MenuFinish(QMenu& menu) : QObject(&menu), menu_(menu) {
        setObjectName(QLatin1String(kFinishName));
        menu.installEventFilter(this);
        FollowTheme();
        LiveTheme::OnChange(*this, [this]() { FollowTheme(); });
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() != QEvent::Paint || painting_ || !roomy_) {
            return false;
        }
        painting_ = true;
        watched->event(event);   // o Qt pinta o menu inteiro; o atalho sai por cima
        painting_ = false;
        PaintKeys();
        return true;
    }

private:
    void FollowTheme() {
        const bool roomy = ThemeFields::HasRoomyMenus(Theme::Active());
        if (roomy == roomy_) {
            return;
        }
        roomy_ = roomy;
        // Sem fundo próprio, sobra só o que a folha pinta. As marcas valem para a janela que ainda vai nascer.
        const Qt::WindowFlags plain_corners = Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
        menu_.setAttribute(Qt::WA_TranslucentBackground, roomy);
        menu_.setWindowFlags(roomy ? menu_.windowFlags() | plain_corners : menu_.windowFlags() & ~plain_corners);
    }

    void PaintKeys() {
        const ThemeSpec& theme = Theme::Active();
        const QFontMetrics metrics = menu_.fontMetrics();
        const QList<QAction*> actions = menu_.actions();
        int widest = 0;
        for (const QAction* action : actions) {
            widest = std::max(widest, metrics.horizontalAdvance(KeysOf(*action)));
        }
        QPainter painter(&menu_);
        painter.setFont(menu_.font());
        for (QAction* action : actions) {
            const QString keys = KeysOf(*action);
            if (keys.isEmpty()) {
                continue;
            }
            const bool chosen = action == menu_.activeAction() && action->isEnabled();
            QRect column = menu_.actionGeometry(action);
            column.setLeft(column.right() + 1 - theme.metrics.menu.popup_item_pad_right_px - widest);
            column.setWidth(widest);
            painter.fillRect(column.adjusted(-kEraseSparePx, 0, 0, 0), QColor(chosen ? theme.colors.brand.primary_menu_selected : theme.colors.surface.elevated));
            painter.setPen(QColor(action->isEnabled() ? theme.colors.text.secondary : theme.colors.text.disabled));
            painter.drawText(column, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, keys);
        }
    }

    QMenu& menu_;
    bool roomy_ = false;
    bool painting_ = false;
};

} // namespace

void FinishMenu(QMenu& menu) {
    if (!menu.findChild<QObject*>(QLatin1String(kFinishName), Qt::FindDirectChildrenOnly)) {
        new MenuFinish(menu);
    }
    for (const QAction* action : menu.actions()) {
        if (QMenu* inner = action->menu()) {
            FinishMenu(*inner);
        }
    }
}

} // namespace Draw
