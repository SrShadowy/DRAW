#include "tab_drop.hpp"

#include "live_shell.hpp"
#include "panel_box.hpp"
#include "piece_bank.hpp"
#include <QTabBar>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kLinePx = 3;
constexpr int kReachPx = 12;   // a mão desce um pouco ao correr pela fileira

// O widget debaixo do ponteiro na janela de onde se arrasta. Numa janela separada só ela responde: no
// Wayland a posição de uma janela em relação à outra não é conhecida.
QWidget* WidgetAt(const LiveShell& shell, const QWidget& grip, const QPoint& global) {
    const bool same_window = grip.window() == shell.window();
    const QWidget* root = same_window ? static_cast<const QWidget*>(&shell) : grip.window();
    return root->childAt(root->mapFromGlobal(global));
}

TabRects ColorTabRects(const PieceBank& bank) {
    TabRects rects;
    const QTabBar& bar = *bank.ColorTabBar();
    for (int i = 0; i < bar.count(); ++i) {
        rects.emplace_back(bank.PieceOfColorTab(i), bar.tabRect(i));
    }
    return rects;
}

// Antes da primeira aba cujo meio ainda está à frente do ponteiro; passando de todas, depois da última.
DropTarget BetweenTabs(DropTarget::Kind kind, QWidget& row, const TabRects& tabs, const QPoint& global) {
    const int x = row.mapFromGlobal(global).x();
    auto next = std::find_if(tabs.begin(), tabs.end(), [x](const auto& tab) { return x < tab.second.center().x(); });
    DropTarget target;
    target.kind = kind;
    target.tab_row = &row;
    target.after = next == tabs.end();
    const auto& [piece, rect] = target.after ? tabs.back() : *next;
    target.neighbour = piece;
    const int edge = target.after ? rect.right() + 1 : rect.left();
    target.mark = QRect(std::clamp(edge - kLinePx / 2, 0, row.width() - kLinePx), 0, kLinePx, row.height());
    return target;
}

// Navegador e Recentes, que têm lugar de aba dentro da Cor.
bool BelongInColor(const QStringList& pieces) {
    return std::all_of(pieces.begin(), pieces.end(), [](const QString& id) {
        return ColorTabPieces().contains(id) && id != ColorTabPieces().front();
    });
}

} // namespace

DropTarget AimAtTabs(const LiveShell& shell, const QWidget& grip, const QStringList& pieces, const QPoint& pos,
                     DropTarget found) {
    QTabBar* color_bar = shell.Bank().ColorTabBar();
    const bool for_color = color_bar && (&grip == color_bar || BelongInColor(pieces));
    for (const int lift : {0, kReachPx}) {
        const QPoint global = shell.mapToGlobal(pos) - QPoint(0, lift);
        for (QWidget* at = WidgetAt(shell, grip, global); at; at = at->parentWidget()) {
            if (at == color_bar && for_color) {
                return BetweenTabs(DropTarget::Kind::Color, *at, ColorTabRects(shell.Bank()), global);
            }
            const auto* box = qobject_cast<PanelBox*>(at);
            if (box && box->Panels().size() > 1 && box->NameRow()->rect().contains(box->NameRow()->mapFromGlobal(global))) {
                return BetweenTabs(DropTarget::Kind::TabRow, *box->NameRow(), box->NameRects(), global);
            }
        }
    }
    // No meio da Cor, quem é de lá volta para dentro em vez de virar aba ao lado dela.
    if (found.kind == DropTarget::Kind::Tab && found.neighbour == ColorTabPieces().front() && for_color &&
        color_bar->count() > 0) {
        found.kind = DropTarget::Kind::Color;
        found.neighbour = shell.Bank().PieceOfColorTab(color_bar->count() - 1);
        found.after = true;
    }
    return found;
}

} // namespace Draw::Zones
