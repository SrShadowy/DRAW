#pragma once

#include "../../brush/brush_sensors.hpp"
#include <QWidget>
#include <memory>
#include <vector>

namespace Ui {
class BrushSensorsForm;
}

namespace Draw {

// Editor de pincel, bloco 5 — aba "Sensores" (layout em brush_sensors_form.ui): a lista de ligações
// (o que muda ← o que comanda) e, para a escolhida, alvo, entrada e curva. Cada mudança emite a lista
// nova; quem a recebe põe no pincel e o teste/miniatura refazem ao vivo.
class BrushSensorsForm : public QWidget {
    Q_OBJECT

public:
    explicit BrushSensorsForm(QWidget* parent = nullptr);
    ~BrushSensorsForm() override;

    void SetSensors(const std::vector<SensorLink>& links);   // não emite
    [[nodiscard]] const std::vector<SensorLink>& Sensors() const noexcept { return links_; }

signals:
    void sensorsChanged(const std::vector<SensorLink>& links);

private:
    void RebuildList();
    void ShowCurrent();
    void OnLinkEdited();
    void ApplyCurve(const std::vector<CurvePoint>& curve);
    [[nodiscard]] int Current() const;

    std::unique_ptr<Ui::BrushSensorsForm> ui_;
    std::vector<SensorLink> links_;
    bool loading_ = false;
};

} // namespace Draw
