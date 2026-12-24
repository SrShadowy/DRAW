#include "history_panel_widget.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <iterator>
#include <utility>

namespace Draw {

namespace {

constexpr int kTargetRole = Qt::UserRole;   // quantos passos ficam feitos ao clicar na linha
constexpr int kPanelMarginPx = 4;
constexpr int kPanelSpacingPx = 4;
constexpr int kRowIndentPx = 14;
constexpr size_t kMinGroupSteps = 2;        // passos iguais seguidos para virar um grupo

HistoryPanelWidget::Step StepOf(const HistoryItem& item) {
    return {QString::fromStdString(item.description), item.layer_id > 0 ? item.layer_id : -1};
}

} // namespace

HistoryPanelWidget::HistoryPanelWidget(CanvasWidget& canvas, QWidget* parent) : QWidget(parent), canvas_(canvas) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(kPanelMarginPx, kPanelMarginPx, kPanelMarginPx, kPanelMarginPx);
    layout->setSpacing(kPanelSpacingPx);

    list_ = new QTreeWidget(this);
    list_->setObjectName(QStringLiteral("historyList"));
    list_->setHeaderHidden(true);
    list_->setIndentation(kRowIndentPx);
    list_->setUniformRowHeights(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setExpandsOnDoubleClick(false);
    list_->setFocusPolicy(Qt::NoFocus);   // os atalhos continuam no canvas
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout();
    undo_ = new QPushButton(UiText::tr("Desfazer"), this);
    redo_ = new QPushButton(UiText::tr("Refazer"), this);
    for (QPushButton* button : {undo_, redo_}) {
        button->setFocusPolicy(Qt::NoFocus);
        buttons->addWidget(button);
    }
    layout->addLayout(buttons);
    summary_ = new QLabel(this);
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    connect(list_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) { OnRowClicked(item); });
    connect(list_, &QTreeWidget::itemExpanded, this,
            [this](QTreeWidgetItem* item) { expanded_.insert(item->child(0)->data(0, kTargetRole).toInt()); });
    connect(list_, &QTreeWidget::itemCollapsed, this,
            [this](QTreeWidgetItem* item) { expanded_.erase(item->child(0)->data(0, kTargetRole).toInt()); });
    connect(undo_, &QPushButton::clicked, &canvas_, &CanvasWidget::Undo);
    connect(redo_, &QPushButton::clicked, &canvas_, &CanvasWidget::Redo);
}

void HistoryPanelWidget::SetRoomSource(RoomSource source) {
    room_source_ = std::move(source);
    ScheduleRefresh();
}

void HistoryPanelWidget::ScheduleRefresh() {
    if (refresh_pending_ || !isVisible()) {
        return;
    }
    refresh_pending_ = true;
    QTimer::singleShot(0, this, [this]() {
        refresh_pending_ = false;
        Refresh();
    });
}

void HistoryPanelWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    Refresh();
}

HistoryPanelWidget::Steps HistoryPanelWidget::ReadSteps() const {
    if (room_source_) {
        if (std::optional<Steps> room = room_source_()) {
            return *std::move(room);
        }
    }
    const HistoryManager& history = std::as_const(canvas_).History();
    Steps steps;
    steps.old_steps_dropped = history.DroppedOldSteps();
    for (const HistoryItem& item : history.UndoItems()) {
        steps.done.push_back(StepOf(item));
    }
    const auto& redo = history.RedoItems();
    std::transform(redo.rbegin(), redo.rend(), std::back_inserter(steps.undone), StepOf);
    return steps;
}

QString HistoryPanelWidget::RowText(const Step& step) const {
    const auto canvas = canvas_.GetCanvas();
    const Layer* layer = canvas && step.layer_id >= 0 ? canvas->FindLayerById(step.layer_id) : nullptr;
    const QString name = UiText::FromEngine(step.name.toStdString());
    return layer ? QString("%1 — %2").arg(name, QString::fromStdString(layer->Name())) : name;
}

void HistoryPanelWidget::Refresh() {
    Steps steps = ReadSteps();
    std::vector<QString> layers;
    for (const auto* list : {&steps.done, &steps.undone}) {
        for (const Step& step : *list) {
            layers.push_back(RowText(step));
        }
    }
    if (!built_ || steps != shown_ || layers != shown_layers_) {
        shown_ = std::move(steps);
        shown_layers_ = std::move(layers);
        Rebuild();
    }
    undo_->setEnabled(!shown_.done.empty());
    redo_->setEnabled(!shown_.undone.empty());
    if (shown_.in_room) {
        summary_->setText(UiText::tr("Sala: só os seus passos · %1 feito(s), %2 desfeito(s)")
                              .arg(shown_.done.size())
                              .arg(shown_.undone.size()));
        return;
    }
    const HistoryManager& history = std::as_const(canvas_).History();
    constexpr size_t kBytesPerMb = 1024 * 1024;
    summary_->setText(UiText::tr("%1 de %2 passos · %3 de %4 MB")
                          .arg(shown_.done.size() + shown_.undone.size())
                          .arg(history.MaxSteps())
                          .arg((history.CurrentMemoryBytes() + kBytesPerMb - 1) / kBytesPerMb)
                          .arg(history.MaxMemoryBytes() / kBytesPerMb));
}

QTreeWidgetItem* HistoryPanelWidget::MakeRow(const QString& text, int target, bool undone) {
    auto* item = new QTreeWidgetItem(QStringList{text});
    item->setData(0, kTargetRole, target);
    item->setToolTip(0, text);
    if (undone) {
        QFont font = list_->font();
        font.setItalic(true);
        item->setFont(0, font);
        item->setForeground(0, list_->palette().brush(QPalette::Disabled, QPalette::Text));
    }
    return item;
}

void HistoryPanelWidget::AddRows(const std::vector<Step>& steps, int first_target, bool undone) {
    for (size_t begin = 0; begin < steps.size();) {
        size_t end = begin + 1;
        while (end < steps.size() && steps[end] == steps[begin]) {
            ++end;
        }
        const QString text = RowText(steps[begin]);
        const int first = first_target + static_cast<int>(begin);
        const int last = first_target + static_cast<int>(end) - 1;
        QTreeWidgetItem* row = nullptr;
        if (end - begin < kMinGroupSteps) {
            row = MakeRow(text, first, undone);
        } else {
            row = MakeRow(QString("%1  × %2").arg(text).arg(end - begin), last, undone);
            for (int target = first; target <= last; ++target) {
                row->addChild(MakeRow(QString("%1  %2").arg(text).arg(target - first + 1), target, undone));
            }
        }
        list_->addTopLevelItem(row);
        row->setExpanded(expanded_.count(first) != 0);
        begin = end;
    }
}

void HistoryPanelWidget::Rebuild() {
    built_ = true;
    const QSignalBlocker blocker(list_);   // remontar não é abrir nem fechar grupo
    list_->clear();
    const QString start = shown_.old_steps_dropped ? UiText::tr("Início (passos mais antigos já saíram)")
                          : shown_.in_room         ? UiText::tr("Início dos seus passos")
                                                   : UiText::tr("Início");
    list_->addTopLevelItem(MakeRow(start, 0, false));
    AddRows(shown_.done, 1, false);
    const int current_row = list_->topLevelItemCount() - 1;
    AddRows(shown_.undone, static_cast<int>(shown_.done.size()) + 1, true);

    QTreeWidgetItem* current = list_->topLevelItem(current_row);
    if (current->isExpanded()) {
        current = current->child(current->childCount() - 1);
    }
    list_->setCurrentItem(current);
    list_->scrollToItem(current);
}

void HistoryPanelWidget::OnRowClicked(QTreeWidgetItem* item) {
    const int shown = static_cast<int>(shown_.done.size());
    const int target = item->data(0, kTargetRole).toInt();
    if (target != shown) {
        canvas_.GoToHistoryStep(target, shown);
    }
    // Refaz a lista mesmo se nada mudou (traço em andamento, sala recusou): a marca volta ao passo
    // atual. Fora deste aviso: a linha clicada ainda está em uso por quem chamou.
    built_ = false;
    ScheduleRefresh();
}

} // namespace Draw
