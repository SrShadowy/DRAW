#pragma once

#include "shortcut_actions.hpp"
#include <QKeySequence>
#include <QList>
#include <QPointer>
#include <array>
#include <optional>
#include <utility>
#include <vector>

class QAction;

namespace Draw {

using ShortcutBinds = std::array<QKeySequence, kShortcutSlotsPerAction>;

enum class ShortcutAssignStatus : uint8_t {
    Ok,
    Conflict,          // a combinacao ja pertence a outra acao (ou a outro slot desta)
    Reserved,          // TAB / Shift+TAB (F10) e Espaco (pan) nunca sao editaveis
    InvalidSequence,   // mais de uma combinacao em sequencia (ex.: "Ctrl+K, Ctrl+C")
    UsedByBrush        // F34f: atalho de um pincel (so a pagina de Preferencias devolve este)
};

struct ShortcutAssignResult {
    ShortcutAssignStatus status = ShortcutAssignStatus::Ok;
    std::optional<ShortcutAction> occupant;   // so em Conflict

    [[nodiscard]] bool Ok() const noexcept { return status == ShortcutAssignStatus::Ok; }
};

// F12 — tabela acao -> ate 3 combinacoes, todas ativas ao mesmo tempo. Valor puro (copiavel): o
// dialogo de Preferencias edita uma copia e so devolve ao confirmar. Toda escrita passa por Assign,
// que recusa conflito (nunca move a combinacao de uma acao para outra sozinho).
class ShortcutRegistry {
public:
    ShortcutRegistry();

    [[nodiscard]] static ShortcutBinds DefaultBinds(ShortcutAction action);
    [[nodiscard]] static bool IsReserved(const QKeySequence& sequence);
    // Tecla modificadora sozinha (AltGr, Super, Shift...): não é atalho. O QKeySequenceEdit do Qt
    // ignora Shift/Ctrl/Alt/Meta, mas grava AltGr e Super como uma tecla desconhecida.
    [[nodiscard]] static bool IsModifierOnlyKey(int key) noexcept;

    [[nodiscard]] const ShortcutBinds& Binds(ShortcutAction action) const noexcept;
    // Combinacoes nao vazias, na ordem dos slots (para QAction::setShortcuts).
    [[nodiscard]] QList<QKeySequence> ActiveSequences(ShortcutAction action) const;
    [[nodiscard]] std::optional<ShortcutAction> Find(const QKeySequence& sequence) const;

    // Sequencia vazia = limpar o slot. Recusa deixa a tabela intacta.
    ShortcutAssignResult Assign(ShortcutAction action, size_t slot, const QKeySequence& sequence);
    void Clear(ShortcutAction action, size_t slot);
    void ResetToDefaults();
    void ResetToDefaults(ShortcutAction action);

    // Persistencia: so as acoes diferentes do padrao. Apply parte dos padroes; registro com acao
    // desconhecida, texto invalido ou conflito entre duas personalizadas e ignorado slot a slot (fica
    // o padrao). Contra um padrao de fabrica a escolha da pessoa ganha: uma versao nova pode ter
    // dado a outra acao a tecla que ela ja usava.
    [[nodiscard]] std::vector<ShortcutOverrideRecord> ToOverrides() const;
    void ApplyOverrides(const std::vector<ShortcutOverrideRecord>& records);

    bool operator==(const ShortcutRegistry& other) const = default;

private:
    std::optional<std::pair<ShortcutAction, size_t>> Locate(const QKeySequence& sequence) const;

    std::array<ShortcutBinds, kShortcutActionCount> binds_;
};

// Liga QActions de menu ao registry: cada uma recebe as combinacoes da sua acao, para a dica do
// menu nunca divergir do que o teclado faz. QPointer: acao destruida e so ignorada.
class ShortcutActionBinder {
public:
    void Bind(ShortcutAction action, QAction* qaction, const ShortcutRegistry& registry);
    void ApplyAll(const ShortcutRegistry& registry) const;
    // QAction do menu ligada a `action` (nullptr se não houver), para disparar sem teclado (F48).
    [[nodiscard]] QAction* Find(ShortcutAction action) const;
    [[nodiscard]] std::optional<ShortcutAction> ActionOf(const QAction* qaction) const;

private:
    std::vector<std::pair<ShortcutAction, QPointer<QAction>>> bound_;
};

} // namespace Draw
