#pragma once

#include "../../brush/brush_param_catalog.hpp"
#include <QWidget>
#include <vector>

class QGridLayout;
class QGroupBox;
class QLabel;

namespace Draw {

// F21c — controles do editor de pincel gerados do catálogo (F21a): uma seção por grupo, um controle
// por parâmetro guardado no preset, só os que valem para o modo escolhido e que batem com a busca.
// Carregar (SetParams) nunca escreve de volta pelos controles: arredondar um valor importado só
// acontece se o usuário mexer naquele controle.
class BrushParamForm : public QWidget {
    Q_OBJECT

public:
    explicit BrushParamForm(QWidget* parent = nullptr);

    void SetParams(const BrushParams& params);
    [[nodiscard]] const BrushParams& Params() const noexcept { return params_; }
    void SetFilter(const QString& text);
    // Controle de um parâmetro (testes e foco); nullptr se não existe no formulário.
    [[nodiscard]] QWidget* ControlFor(BrushParamId pid) const;
    [[nodiscard]] bool IsRowVisible(BrushParamId pid) const;

signals:
    void paramsChanged(const BrushParams& params);

private:
    struct Row {
        const BrushParamDesc* desc = nullptr;
        QLabel* label = nullptr;
        QWidget* slider = nullptr;   // QSlider (real/inteiro) ou nulo
        QWidget* control = nullptr;  // QDoubleSpinBox, QCheckBox ou QComboBox
        QGroupBox* group = nullptr;
        double scale = 1;            // valor mostrado = valor do parâmetro × scale (ex.: %)
        int decimals = 0;
    };

    void BuildRow(Row& row, QGridLayout* grid, int line);
    void ShowValue(const Row& row);
    void Write(const Row& row, double value);
    void RefreshVisibility();

    BrushParams params_;
    std::vector<Row> rows_;
    std::vector<QGroupBox*> groups_;
    QString filter_;
};

} // namespace Draw
