#include "doc_tab_bar.hpp"
#include "../theme/live_theme.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QToolButton>

namespace Draw {

DocTabBar::DocTabBar(QWidget* parent) : QTabBar(parent) {
    setObjectName("DocTabBar");
    // O × proprio entra no lugar do botao de fechar padrao (os dois disputariam o lado direito).
    setTabsClosable(false);
}

void DocTabBar::tabInserted(int index) {
    QTabBar::tabInserted(index);

    auto* holder = new QWidget(this);
    holder->setObjectName("DocTabButtons");
    LiveTheme::Style(*holder, []() {
        const int veil = LiveTheme::Tone(Qt::white).red();   // clareia no escuro, escurece no claro
        return QStringLiteral(
            "QWidget#DocTabButtons { background: transparent; }"
            "QToolButton { background: transparent; border: none; border-radius: 3px; padding: 1px; }"
            "QToolButton:hover { background: rgba(%1, %1, %1, 0.14); }"
            "QToolButton:pressed { background: rgba(%1, %1, %1, 0.22); }").arg(veil);
    });
    auto* row = new QHBoxLayout(holder);
    row->setContentsMargins(2, 0, 4, 0);
    row->setSpacing(2);

    constexpr int kTabBtnSize = 18;
    constexpr int kTabIconSize = 12;
    auto* btn_float = FloatingCanvasHost::MakeTitleButton(
        UiIcons::Detach(kTabIconSize), UiText::tr("Desacoplar a aba numa janela propria (Ctrl+Shift+F)"), holder);
    btn_float->setObjectName("DocTabFloatButton");
    btn_float->setFixedSize(kTabBtnSize, kTabBtnSize);
    btn_float->setIconSize(QSize(kTabIconSize, kTabIconSize));
    auto* btn_close = FloatingCanvasHost::MakeTitleButton(
        UiIcons::Close(kTabIconSize), UiText::tr("Fechar documento (Ctrl+W)"), holder);
    btn_close->setObjectName("DocTabCloseButton");
    btn_close->setFixedSize(kTabBtnSize, kTabBtnSize);
    btn_close->setIconSize(QSize(kTabIconSize, kTabIconSize));
    row->addWidget(btn_float);
    row->addWidget(btn_close);

    connect(btn_float, &QToolButton::clicked, this, [this, holder]() {
        const int tab = IndexOfButtons(holder);
        if (tab >= 0) {
            emit floatRequested(tab);
        }
    });
    connect(btn_close, &QToolButton::clicked, this, [this, holder]() {
        const int tab = IndexOfButtons(holder);
        if (tab >= 0) {
            emit tabCloseRequested(tab);
        }
    });
    setTabButton(index, QTabBar::RightSide, holder);
}

int DocTabBar::IndexOfButtons(const QWidget* holder) const {
    for (int i = 0; i < count(); ++i) {
        if (tabButton(i, QTabBar::RightSide) == holder) {
            return i;
        }
    }
    return -1;
}

} // namespace Draw
