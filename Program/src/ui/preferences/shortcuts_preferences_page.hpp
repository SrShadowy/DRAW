#pragma once

#include "../shortcuts/shortcut_registry.hpp"
#include <QString>
#include <QWidget>
#include <array>

class QKeySequenceEdit;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace Draw {

// F12 — Preferencias -> Atalhos. Acoes agrupadas por categoria, 3 capturadores de tecla por linha,
// busca e "Restaurar atalhos padrão". Edita uma COPIA do registry; o dialogo grava ao confirmar.
// Conflito e recusado: o capturador volta ao bind anterior e `assignmentRefused` nomeia a acao
// ocupante (o dialogo mostra a mensagem; o teste so escuta o sinal).
class ShortcutsPreferencesPage : public QWidget {
    Q_OBJECT

public:
    explicit ShortcutsPreferencesPage(const ShortcutRegistry& current, QWidget* parent = nullptr);

    [[nodiscard]] const ShortcutRegistry& Edited() const noexcept { return edited_; }
    // Recarrega todos os capturadores (ex.: "Restaurar padrões" geral do dialogo).
    void SetRegistry(const ShortcutRegistry& registry);
    // Mesmo caminho do capturador: atribui ou recusa (emitindo assignmentRefused) e sincroniza a UI.
    ShortcutAssignResult TryAssign(ShortcutAction action, size_t slot, const QKeySequence& sequence);
    void ApplyFilter(const QString& text);

    [[nodiscard]] QKeySequenceEdit* EditorFor(ShortcutAction action, size_t slot) const;
    [[nodiscard]] bool IsRowVisible(ShortcutAction action) const;

signals:
    void assignmentRefused(const QString& message);

protected:
    // Engole AltGr/Super sozinhos antes do capturador (senão viram um símbolo desconhecido).
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void BuildTree();
    void CommitEditor(ShortcutAction action, size_t slot);
    void RefreshEditor(ShortcutAction action, size_t slot);
    void RefreshAllEditors();
    [[nodiscard]] QString RefusalMessage(ShortcutAction action, const QKeySequence& sequence,
                                         const ShortcutAssignResult& result) const;

    ShortcutRegistry edited_;
    QLineEdit* search_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    std::array<std::array<QKeySequenceEdit*, kShortcutSlotsPerAction>, kShortcutActionCount>
        editors_{};
    std::array<QTreeWidgetItem*, kShortcutActionCount> rows_{};
};

} // namespace Draw
