#pragma once

#include "../../io/user_settings_input_io.hpp"
#include <QString>
#include <QWidget>
#include <array>

class QComboBox;
class QVBoxLayout;

namespace Draw {

// F48 — Preferências → Teclas e caneta. Uma tecla (Nenhuma/Shift/Ctrl/Alt/Espaço) por função de
// modificador e uma ação por botão lateral da caneta; e, da F36c, o sentido de cada eixo do
// Ctrl+Alt + arrastar do pincel. Edita uma CÓPIA; o diálogo grava ao confirmar.
// Conflito é recusado como na página de Atalhos: a escolha volta e `assignmentRefused` explica.
class InputPreferencesPage : public QWidget {
    Q_OBJECT

public:
    explicit InputPreferencesPage(const InputSettings& current, QWidget* parent = nullptr);

    [[nodiscard]] const InputSettings& Edited() const noexcept { return edited_; }
    void SetSettings(const InputSettings& settings);
    // Mesmo caminho do combo: atribui ou recusa (emitindo assignmentRefused). true = aceito.
    bool TryAssignModifier(ModifierFunction function, ModifierKey key);
    void SetPenButton(PenButton button, const PenButtonBinding& binding);
    void SetBrushDrag(const BrushDragSettings& brush_drag);   // F36c

    [[nodiscard]] QComboBox* ModifierCombo(ModifierFunction function) const;
    [[nodiscard]] QComboBox* PenActionCombo(PenButton button) const;
    [[nodiscard]] QComboBox* PenShortcutCombo(PenButton button) const;
    [[nodiscard]] QComboBox* BrushDragSizeCombo() const noexcept { return brush_drag_size_combo_; }
    [[nodiscard]] QComboBox* BrushDragDensityCombo() const noexcept { return brush_drag_density_combo_; }

signals:
    void assignmentRefused(const QString& message);

private:
    void RefreshAll();
    void CommitPenButton(PenButton button);
    void BuildBrushDragBox(QVBoxLayout* layout);

    InputSettings edited_;
    std::array<QComboBox*, kModifierFunctionCount> modifier_combos_{};
    std::array<QComboBox*, kPenButtonCount> pen_action_combos_{};
    std::array<QComboBox*, kPenButtonCount> pen_shortcut_combos_{};
    QComboBox* brush_drag_size_combo_ = nullptr;      // dado: down_grows_size
    QComboBox* brush_drag_density_combo_ = nullptr;   // dado: left_raises_density
};

} // namespace Draw
