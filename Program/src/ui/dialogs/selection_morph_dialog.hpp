#pragma once

#include <QDialog>
#include <cstdint>

class QCheckBox;
class QSpinBox;

namespace Draw {

// "Expandir"/"Encolher" a borda da seleção (Selection::Morph). O valor e o arredondamento são
// pedidos a cada uso; o padrão (1 px, canto reto) é o mesmo da caixa do menu Seleção.
class SelectionMorphDialog : public QDialog {
    Q_OBJECT

public:
    explicit SelectionMorphDialog(bool expand, QWidget* parent = nullptr);

    [[nodiscard]] int32_t Pixels() const;
    [[nodiscard]] bool RoundCorner() const;

private:
    QSpinBox* spin_pixels_ = nullptr;
    QCheckBox* check_round_ = nullptr;
};

} // namespace Draw
