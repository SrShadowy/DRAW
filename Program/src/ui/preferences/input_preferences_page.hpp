#pragma once

#include "../../io/user_settings_input_io.hpp"
#include <QString>
#include <QWidget>
#include <array>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QVBoxLayout;

namespace Draw {

// F48 — Preferências → Caneta e teclas. Uma tecla (Nenhuma/Shift/Ctrl/Alt/Espaço) por função de
// modificador e uma ação por botão lateral da caneta; e, da F36c, o sentido de cada eixo do
// Ctrl+Alt + arrastar do pincel. Da F59, a leitura da mesa por WinTab (só aparece no Windows).
// Edita uma CÓPIA; o diálogo grava ao confirmar. Conflito é recusado como na página de Atalhos: a
// escolha volta e `assignmentRefused` explica.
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
    // F59: ler a mesa por WinTab (Windows; fora dele a caixa fica escondida e a opção só persiste).
    void SetUseWinTab(bool use_wintab);
    [[nodiscard]] bool UseWinTab() const noexcept { return edited_.use_wintab; }
    // Traço pesado: guardar os movimentos da caneta e pintá-los em fatias (InputSettings::stroke_queue).
    void SetStrokeQueue(bool stroke_queue);
    // Experimental: pincelada de pigmento em segundo plano (InputSettings::stroke_worker).
    void SetStrokeWorker(bool stroke_worker);

    [[nodiscard]] QComboBox* ModifierCombo(ModifierFunction function) const;
    [[nodiscard]] QComboBox* PenActionCombo(PenButton button) const;
    [[nodiscard]] QComboBox* PenShortcutCombo(PenButton button) const;
    [[nodiscard]] QComboBox* BrushDragSizeCombo() const noexcept { return brush_drag_size_combo_; }
    [[nodiscard]] QComboBox* BrushDragDensityCombo() const noexcept { return brush_drag_density_combo_; }
    [[nodiscard]] QCheckBox* WinTabCheck() const noexcept { return wintab_check_; }
    // As opções de traço pesado: nascem nesta página, e o diálogo as leva para a aba Desempenho.
    [[nodiscard]] QGroupBox* HeavyStrokeBox() const noexcept { return heavy_stroke_box_; }
    [[nodiscard]] QCheckBox* StrokeQueueCheck() const noexcept { return stroke_queue_check_; }
    [[nodiscard]] QCheckBox* StrokeWorkerCheck() const noexcept { return stroke_worker_check_; }

signals:
    void assignmentRefused(const QString& message);

private:
    void RefreshAll();
    void CommitPenButton(PenButton button);
    void BuildBrushDragBox(QVBoxLayout* layout);
    void ResetKeysAndButtons();
    void BuildHeavyStrokeBox(QVBoxLayout* layout);

    InputSettings edited_;
    std::array<QComboBox*, kModifierFunctionCount> modifier_combos_{};
    std::array<QComboBox*, kPenButtonCount> pen_action_combos_{};
    std::array<QComboBox*, kPenButtonCount> pen_shortcut_combos_{};
    QComboBox* brush_drag_size_combo_ = nullptr;      // dado: down_grows_size
    QComboBox* brush_drag_density_combo_ = nullptr;   // dado: left_raises_density
    QCheckBox* wintab_check_ = nullptr;               // F59: use_wintab (escondida fora do Windows)
    QGroupBox* heavy_stroke_box_ = nullptr;
    QCheckBox* stroke_queue_check_ = nullptr;         // stroke_queue
    QCheckBox* stroke_worker_check_ = nullptr;        // stroke_worker (experimental)
};

} // namespace Draw
