#pragma once

#include "../../tools/sheet_guides.hpp"
#include <QDialog>
#include <array>
#include <memory>
#include <vector>

class QDoubleSpinBox;

namespace Ui {
class SheetMarginsDialog;
}

namespace Draw {

// F41i — margens da folha: medida por lado, sangria e modelos (de fábrica e da pessoa). A folha mostra o
// resultado enquanto se mexe; quem abre devolve as margens de antes se a pessoa cancelar.
class SheetMarginsDialog : public QDialog {
    Q_OBJECT

public:
    SheetMarginsDialog(const SheetMargins& margins, std::vector<MarginTemplate> own, int32_t width, int32_t height,
                       double dpi, QWidget* parent = nullptr);
    ~SheetMarginsDialog() override;

    [[nodiscard]] SheetMargins Margins() const;
    // Guarda as medidas de agora com este nome; nome já usado troca as medidas dele.
    void SaveModel(const QString& name);

signals:
    void marginsChanged(const SheetMargins& margins);
    void modelsChanged(const std::vector<MarginTemplate>& own);

private:
    void Show(const SheetMargins& margins);
    void ShowUnit(MarginUnit unit);
    void OnModelChosen();
    void OnUnitChosen();
    void OnValueChanged(QDoubleSpinBox* source);
    void Changed();
    void AskNameAndSave();
    void DeleteModel();
    void RefreshModels();

    std::unique_ptr<Ui::SheetMarginsDialog> ui_;
    std::array<QDoubleSpinBox*, 4> sides_{};
    std::vector<MarginTemplate> own_;
    MarginUnit unit_ = MarginUnit::Millimeters;
    int32_t width_;
    int32_t height_;
    double dpi_;
    bool showing_ = false;   // preenchendo os campos: as mudanças não são da pessoa
};

} // namespace Draw
