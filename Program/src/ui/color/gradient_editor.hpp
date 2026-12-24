#pragma once

#include "../../core/effects/gradient_ramp.hpp"
#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QPushButton;
class QSpinBox;

namespace Draw {

class GradientBar;

// F55 — Propriedades [Gradiente]: os presets, a barra com as paradas e a parada escolhida. Mudar qualquer
// coisa já vale para o próximo degradê; "Salvar…" guarda o que está em uso como preset.
class GradientEditor : public QWidget {
    Q_OBJECT

public:
    explicit GradientEditor(QWidget* parent = nullptr);

    // Mostra sem emitir `changed`.
    void SetLibrary(const GradientLibrary& library);
    [[nodiscard]] const GradientLibrary& Library() const noexcept { return library_; }
    void SetColors(Color32 primary, Color32 secondary);

    // Guarda o degradê em uso com esse nome, por cima do preset da pessoa que já o tiver. false = nome
    // vazio ou de fábrica, ou lista cheia.
    bool SaveAs(const QString& name);
    void DeleteActivePreset();        // o degradê continua em uso
    int AddPresets(const std::vector<GradientPreset>& presets);
    void RemoveSelectedStop();
    void SetSelectedColor(Color32 color);

    [[nodiscard]] GradientBar* Bar() const noexcept { return bar_; }
    [[nodiscard]] QComboBox* PresetCombo() const noexcept { return presets_; }
    [[nodiscard]] QComboBox* TypeCombo() const noexcept { return type_; }
    [[nodiscard]] QComboBox* SourceCombo() const noexcept { return source_; }
    [[nodiscard]] QSpinBox* OpacitySpin() const noexcept { return opacity_; }
    [[nodiscard]] QPushButton* RemoveButton() const noexcept { return remove_; }
    [[nodiscard]] QPushButton* DeleteButton() const noexcept { return delete_; }

signals:
    void changed(const GradientLibrary& library);

protected:
    void showEvent(QShowEvent* event) override;

private:
    void ChoosePreset(int index);
    void AskName();
    void AskColor();
    template <typename Change>
    void ChangeSelectedStop(Change change);
    void AdoptActive(const GradientPreset& gradient, int selected);
    void SyncPresets();   // lista, miniaturas e botões
    void SyncStop();      // campos da parada escolhida
    [[nodiscard]] int ActivePresetOfUser() const;   // -1 = de fábrica ou modificado

    GradientLibrary library_;
    Color32 primary_ = Color32::Black();
    Color32 secondary_ = Color32::White();
    QComboBox* type_ = nullptr;
    QComboBox* presets_ = nullptr;
    GradientBar* bar_ = nullptr;
    QComboBox* source_ = nullptr;
    QPushButton* color_ = nullptr;
    QDoubleSpinBox* position_ = nullptr;
    QSpinBox* opacity_ = nullptr;
    QPushButton* remove_ = nullptr;
    QPushButton* delete_ = nullptr;
};

} // namespace Draw
