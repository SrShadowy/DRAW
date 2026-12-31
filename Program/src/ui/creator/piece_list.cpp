#include "piece_list.hpp"

#include "../common/ui_text.hpp"
#include "creator_look.hpp"
#include "edit_overlay.hpp"
#include "../interface/piece_icons.hpp"
#include <QHeaderView>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {
constexpr int kIdRole = Qt::UserRole;
}

PieceList::PieceList(Model& model, QWidget* parent) : QTreeWidget(parent), model_(model) {
    setObjectName(QStringLiteral("pieceList"));
    setColumnCount(2);
    setHeaderHidden(true);
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header()->setStretchLastSection(false);
    setRootIsDecorated(false);
    setDragEnabled(true);
    setAllColumnsShowFocus(true);
    setIconSize(QSize(kPieceIconPx, kPieceIconPx));
    setIndentation(0);
    QTreeWidgetItem* group = nullptr;
    for (const PieceInfo& info : PieceCatalog()) {
        const QString name = UiText::tr(info.group);
        if (!group || group->text(0) != name) {
            group = new QTreeWidgetItem(this, {name});
            group->setFlags(Qt::ItemIsEnabled);
            QFont bold = font();
            bold.setBold(true);
            group->setFont(0, bold);
            group->setFirstColumnSpanned(true);
        }
        auto* item = new QTreeWidgetItem(group, {UiText::tr(info.name)});
        item->setData(0, kIdRole, QString::fromLatin1(info.id));
        item->setIcon(0, PieceIcon(QString::fromLatin1(info.id), QColor(Look::kInk)));
        item->setToolTip(0, UiText::tr(info.hint));
    }
    expandAll();
    connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) { Use(*item); });
    connect(&model, &Model::changed, this, &PieceList::Refresh);
    Refresh();
}

void PieceList::Refresh() {
    for (int g = 0; g < topLevelItemCount(); ++g) {
        for (int i = 0; i < topLevelItem(g)->childCount(); ++i) {
            QTreeWidgetItem* item = topLevelItem(g)->child(i);
            const QString id = item->data(0, kIdRole).toString();
            const int zone = model_.Spec().IndexOfZoneWith(id);
            const bool loose = model_.Spec().IndexOfFloatingWith(id) >= 0;
            item->setText(1, zone >= 0 ? ZoneName(static_cast<ZoneId>(zone)) : loose ? UiText::tr("Solta") : QString());
        }
    }
}

void PieceList::Filter(const QString& text) {
    for (int g = 0; g < topLevelItemCount(); ++g) {
        QTreeWidgetItem* group = topLevelItem(g);
        bool any = false;
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem* item = group->child(i);
            const bool match = (group->text(0) + ' ' + item->text(0)).contains(text.trimmed(), Qt::CaseInsensitive);
            item->setHidden(!match);
            any = any || match;
        }
        group->setHidden(!any);
    }
}

void PieceList::Use(const QTreeWidgetItem& item) {
    const QString id = item.data(0, kIdRole).toString();
    if (id.isEmpty()) {
        return;
    }
    if (model_.Spec().IndexOfZoneWith(id) >= 0) {
        model_.SelectPiece(id);
    } else {
        model_.Place(id, model_.Zone());
    }
}

void PieceList::startDrag(Qt::DropActions) {
    const QString id = currentItem() ? currentItem()->data(0, kIdRole).toString() : QString();
    if (!id.isEmpty()) {
        DragPiece(this, id);
    }
}

} // namespace Draw::Creator
