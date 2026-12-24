#pragma once

#include <QListWidget>
#include <QScrollBar>

namespace Draw {

// Refazer as linhas não pode mexer no scroll: marcar de novo a linha ativa faz o Qt rolar até ela, e
// quem ocultou uma camada longe dali perdia o lugar. Criar antes de limpar a lista; Restore no fim.
class LayerListScroll {
public:
    explicit LayerListScroll(QListWidget& list) : list_(list), value_(list.verticalScrollBar()->value()) {
        const QListWidgetItem* current = list.currentItem();
        active_was_in_view_ = current && list.viewport()->rect().contains(list.visualItemRect(current));
    }

    // A linha ativa só é procurada se a camada ativa mudou ou já estava inteira à vista.
    void Restore(bool active_changed) {
        list_.doItemsLayout();   // sem isto a barra ainda não tem a altura das linhas novas
        list_.verticalScrollBar()->setValue(value_);
        if (list_.currentItem() && (active_changed || active_was_in_view_)) {
            list_.scrollToItem(list_.currentItem(), QAbstractItemView::EnsureVisible);
        }
    }

private:
    QListWidget& list_;
    int value_ = 0;
    bool active_was_in_view_ = false;
};

} // namespace Draw
