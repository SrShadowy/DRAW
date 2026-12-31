#include "stabilizer_piece.hpp"

#include "../common/ui_text.hpp"
#include "../tool_panels/stabilizer_phrase.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "small_pieces.hpp"
#include <QAbstractItemView>
#include <QComboBox>
#include <QScrollBar>
#include <QStyledItemDelegate>

namespace Draw::Zones {

namespace {

QString PhraseOf(int row) {
    return StabilizerPhrase(static_cast<StabilizerLevel>(row));
}

// Só a lista aberta mostra a frase; fechada, a barra fica com o número.
class LevelRow : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text += QStringLiteral("  –  ") + PhraseOf(index.row());
    }
};

} // namespace

QWidget* MakeStabilizerPiece(ToolPanelWidget& panel, QWidget* parent) {
    QWidget* piece = MakeComboMirror(UiText::tr("Estabilizador"), *panel.StabilizerCombo(), parent);
    auto* levels = piece->findChild<QComboBox*>();
    QAbstractItemView* list = levels->view();
    list->setItemDelegate(new LevelRow(list));
    list->setMinimumWidth(list->sizeHintForColumn(0) + list->verticalScrollBar()->sizeHint().width());
    const auto show = [piece](int row) { piece->setToolTip(PhraseOf(row)); };
    QObject::connect(levels, &QComboBox::currentIndexChanged, piece, show);
    show(levels->currentIndex());
    return piece;
}

} // namespace Draw::Zones
