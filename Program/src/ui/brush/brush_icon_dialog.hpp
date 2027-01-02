#pragma once

#include <QColor>
#include <QDialog>
#include <cstdint>
#include <memory>
#include <vector>

namespace Ui {
class BrushIconDialog;
}

namespace Draw {

// F34 — desenhar o ícone do pincel à mão (forms/brush_icon_dialog.ui). O resultado é um PNG, guardado
// no mesmo lugar da imagem importada.
class BrushIconDialog : public QDialog {
    Q_OBJECT

public:
    // `start`: a imagem que o pincel já tem, para continuar dela; vazia = folha em branco.
    explicit BrushIconDialog(const std::vector<uint8_t>& start, QWidget* parent = nullptr);
    ~BrushIconDialog() override;

    [[nodiscard]] std::vector<uint8_t> PngBytes() const;

private:
    void ChooseInk();
    void SetInk(const QColor& ink);
    void Sync();   // prévias e o que dá para apertar

    std::unique_ptr<Ui::BrushIconDialog> ui_;
    QColor ink_;
};

} // namespace Draw
