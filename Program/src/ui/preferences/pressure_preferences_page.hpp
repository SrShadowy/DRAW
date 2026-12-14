#pragma once

#include "../../brush/pressure_curve.hpp"
#include <QWidget>
#include <vector>

class QLabel;
class QPushButton;

namespace Draw {

class BrushCurveEditor;
class PressureTestPad;

// F49 — Preferências → Pressão da caneta. Uma curva só, para todos os pincéis e todas as mesas:
// o editor de curva dos sensores do pincel (até kMaxCurvePoints pontos), três pontos de partida e
// um campo para testar com a caneta. Edita uma CÓPIA; o diálogo grava ao confirmar.
class PressurePreferencesPage : public QWidget {
    Q_OBJECT

public:
    explicit PressurePreferencesPage(const std::vector<CurvePoint>& current, QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<CurvePoint>& Edited() const noexcept { return edited_; }
    void SetCurve(const std::vector<CurvePoint>& curve);
    void ApplyPreset(PressurePreset preset);

    [[nodiscard]] BrushCurveEditor* CurveEditor() const noexcept { return editor_; }
    [[nodiscard]] PressureTestPad* TestPad() const noexcept { return pad_; }
    [[nodiscard]] QLabel* ReadoutLabel() const noexcept { return readout_; }
    [[nodiscard]] QPushButton* PresetButton(PressurePreset preset) const;

private:
    void ShowReadout(double raw, double adjusted);

    std::vector<CurvePoint> edited_;
    BrushCurveEditor* editor_ = nullptr;
    PressureTestPad* pad_ = nullptr;
    QLabel* readout_ = nullptr;
    QPushButton* linear_button_ = nullptr;
    QPushButton* soft_button_ = nullptr;
    QPushButton* firm_button_ = nullptr;
};

} // namespace Draw
