#include "shortcuts_preferences_page.hpp"
#include "../brush/brush_shortcuts.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <map>

namespace Draw {

namespace {

constexpr int kActionColumn = 0;
constexpr int kFirstSlotColumn = 1;
constexpr int kSlotColumnWidth = 110;

QString Quoted(const QKeySequence& sequence) {
    return QStringLiteral("“%1”").arg(sequence.toString(QKeySequence::NativeText));
}

QString ActionName(ShortcutAction action) {
    const ShortcutActionInfo& info = InfoOf(action);
    return QStringLiteral("“%1” (%2)")
        .arg(UiText::tr(info.label), UiText::tr(CategoryLabel(info.category)));
}

} // namespace

ShortcutsPreferencesPage::ShortcutsPreferencesPage(const ShortcutRegistry& current,
                                                   QWidget* parent)
    : QWidget(parent), edited_(current) {
    auto* layout = new QVBoxLayout(this);

    auto* note = new QLabel(
        UiText::tr("Até 3 combinações por ação, todas valem ao mesmo tempo. Clique num campo e pressione a "
        "combinação; o botão de limpar remove só aquele campo. TAB (modo imersivo) e Espaço "
        "(mover a tela) são reservados."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(UiText::tr("Buscar ação..."));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    tree_ = new QTreeWidget(this);
    tree_->setColumnCount(kFirstSlotColumn + static_cast<int>(kShortcutSlotsPerAction));
    tree_->setHeaderLabels({UiText::tr("Ação"), UiText::tr("Atalho 1"), UiText::tr("Atalho 2"), UiText::tr("Atalho 3")});
    // A coluna da ação fica com o que sobra: as três de atalho cabem sem rolar para o lado.
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(kActionColumn, QHeaderView::Stretch);
    for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
        tree_->setColumnWidth(kFirstSlotColumn + static_cast<int>(slot), kSlotColumnWidth);
    }
    tree_->setSelectionMode(QAbstractItemView::NoSelection);
    tree_->setRootIsDecorated(true);
    layout->addWidget(tree_, 1);
    BuildTree();

    auto* footer = new QHBoxLayout();
    auto* reset = new QPushButton(UiText::tr("Restaurar atalhos padrão"), this);
    footer->addWidget(reset);
    footer->addStretch(1);
    layout->addLayout(footer);

    connect(search_, &QLineEdit::textChanged, this, &ShortcutsPreferencesPage::ApplyFilter);
    connect(reset, &QPushButton::clicked, this, [this]() {
        edited_.ResetToDefaults();
        RefreshAllEditors();
    });
}

void ShortcutsPreferencesPage::BuildTree() {
    std::map<ShortcutCategory, QTreeWidgetItem*> categories;
    for (const auto& info : AllShortcutActions()) {
        QTreeWidgetItem*& category = categories[info.category];
        if (!category) {
            category = new QTreeWidgetItem(tree_);
            category->setText(kActionColumn, UiText::tr(CategoryLabel(info.category)));
            category->setFirstColumnSpanned(true);
            category->setExpanded(true);
        }
        auto* row = new QTreeWidgetItem(category);
        row->setText(kActionColumn, UiText::tr(info.label));
        rows_[static_cast<size_t>(info.action)] = row;

        for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
            auto* editor = new QKeySequenceEdit(tree_);
            editor->setMaximumSequenceLength(1);
            editor->setClearButtonEnabled(true);
            editor->installEventFilter(this);
            editors_[static_cast<size_t>(info.action)][slot] = editor;
            tree_->setItemWidget(row, kFirstSlotColumn + static_cast<int>(slot), editor);
            RefreshEditor(info.action, slot);

            const ShortcutAction action = info.action;
            connect(editor, &QKeySequenceEdit::editingFinished, this,
                    [this, action, slot]() { CommitEditor(action, slot); });
            // Botao de limpar: nao passa por editingFinished. Mas o QKeySequenceEdit tambem emite
            // vazio no INICIO de toda captura; tratar isso como "limpar" apagaria o bind antigo
            // antes de um conflito ser recusado. Adiado um ciclo: limpeza continua vazia, captura
            // ja tem a tecla nova (e quem decide e o editingFinished).
            connect(editor, &QKeySequenceEdit::keySequenceChanged, this,
                    [this, editor, action, slot](const QKeySequence& sequence) {
                        if (!sequence.isEmpty()) {
                            return;
                        }
                        QTimer::singleShot(0, editor, [this, editor, action, slot]() {
                            if (editor->keySequence().isEmpty()) {
                                CommitEditor(action, slot);
                            }
                        });
                    });
        }
    }
}

bool ShortcutsPreferencesPage::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        const auto* key_event = static_cast<QKeyEvent*>(event);
        if (ShortcutRegistry::IsModifierOnlyKey(key_event->key())) {
            return true;   // espera a tecla de verdade; o modificador entra junto com ela
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ShortcutsPreferencesPage::SetRegistry(const ShortcutRegistry& registry) {
    edited_ = registry;
    RefreshAllEditors();
}

ShortcutAssignResult ShortcutsPreferencesPage::TryAssign(ShortcutAction action, size_t slot,
                                                         const QKeySequence& sequence) {
    ShortcutRegistry attempt = edited_;
    ShortcutAssignResult result = attempt.Assign(action, slot, sequence);
    if (result.Ok() && FindBrushByShortcut(sequence)) {
        result.status = ShortcutAssignStatus::UsedByBrush;   // F34f
    }
    if (result.Ok()) {
        edited_ = attempt;
    }
    RefreshEditor(action, slot);
    if (!result.Ok()) {
        emit assignmentRefused(RefusalMessage(action, sequence, result));
    }
    return result;
}

void ShortcutsPreferencesPage::CommitEditor(ShortcutAction action, size_t slot) {
    QKeySequenceEdit* editor = EditorFor(action, slot);
    if (!editor) {
        return;
    }
    const QKeySequence typed = editor->keySequence();
    if (typed == edited_.Binds(action)[slot]) {
        return;
    }
    TryAssign(action, slot, typed);
}

void ShortcutsPreferencesPage::RefreshEditor(ShortcutAction action, size_t slot) {
    QKeySequenceEdit* editor = EditorFor(action, slot);
    if (!editor) {
        return;
    }
    // Recarregar o valor nao e edicao do usuario: sem o bloqueio, o keySequenceChanged vazio
    // voltaria a CommitEditor.
    const QSignalBlocker blocker(editor);
    editor->setKeySequence(edited_.Binds(action)[slot]);
}

void ShortcutsPreferencesPage::RefreshAllEditors() {
    for (const auto& info : AllShortcutActions()) {
        for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
            RefreshEditor(info.action, slot);
        }
    }
    ApplyFilter(search_ ? search_->text() : QString());
}

void ShortcutsPreferencesPage::ApplyFilter(const QString& text) {
    const QString query = text.trimmed();
    for (int c = 0; c < tree_->topLevelItemCount(); ++c) {
        QTreeWidgetItem* category = tree_->topLevelItem(c);
        const bool category_matches =
            category->text(kActionColumn).contains(query, Qt::CaseInsensitive);
        int visible = 0;
        for (int r = 0; r < category->childCount(); ++r) {
            QTreeWidgetItem* row = category->child(r);
            bool match = query.isEmpty() || category_matches ||
                         row->text(kActionColumn).contains(query, Qt::CaseInsensitive);
            // Tambem acha pela tecla ("Ctrl+S" mostra quem usa Ctrl+S).
            for (int col = kFirstSlotColumn; !match && col < tree_->columnCount(); ++col) {
                const auto* editor = qobject_cast<QKeySequenceEdit*>(tree_->itemWidget(row, col));
                match = editor && !editor->keySequence().isEmpty() &&
                        editor->keySequence().toString(QKeySequence::NativeText)
                            .contains(query, Qt::CaseInsensitive);
            }
            row->setHidden(!match);
            visible += match ? 1 : 0;
        }
        category->setHidden(visible == 0);
    }
}

QKeySequenceEdit* ShortcutsPreferencesPage::EditorFor(ShortcutAction action, size_t slot) const {
    if (slot >= kShortcutSlotsPerAction) {
        return nullptr;
    }
    return editors_[static_cast<size_t>(action)][slot];
}

bool ShortcutsPreferencesPage::IsRowVisible(ShortcutAction action) const {
    const QTreeWidgetItem* row = rows_[static_cast<size_t>(action)];
    return row && !row->isHidden() && row->parent() && !row->parent()->isHidden();
}

QString ShortcutsPreferencesPage::RefusalMessage(ShortcutAction action,
                                                 const QKeySequence& sequence,
                                                 const ShortcutAssignResult& result) const {
    switch (result.status) {
        case ShortcutAssignStatus::Conflict:
            if (result.occupant == action) {
                return UiText::tr("%1 já está em outro campo de %2.")
                    .arg(Quoted(sequence), ActionName(action));
            }
            return UiText::tr("%1 já é usado por %2. O atalho anterior foi mantido.")
                .arg(Quoted(sequence), ActionName(*result.occupant));
        case ShortcutAssignStatus::Reserved:
            return UiText::tr("%1 é reservado (TAB: modo imersivo; Espaço: mover a tela) e "
                                  "não pode ser atribuído.")
                .arg(Quoted(sequence));
        case ShortcutAssignStatus::InvalidSequence:
            return UiText::tr("Use uma única combinação de teclas (ex.: Ctrl+Shift+S).");
        case ShortcutAssignStatus::UsedByBrush: {
            const BrushPreset* brush = FindBrushByShortcut(sequence);
            return UiText::tr("%1 já é o atalho do pincel “%2”. Troque-o no editor do pincel, "
                                  "aba Barra de ferramentas.")
                .arg(Quoted(sequence),
                     brush ? QString::fromStdString(brush->name) : QString());
        }
        case ShortcutAssignStatus::Ok:
            break;
    }
    return {};
}

} // namespace Draw
