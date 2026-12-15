#pragma once

#include <QDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QColor>
#include <memory>
#include "../../core/canvas/canvas.hpp"

namespace Ui {
class NewCanvasDialog;
}

namespace Draw {

class NewCanvasDialog : public QDialog {
    Q_OBJECT

public:
    explicit NewCanvasDialog(QWidget* parent = nullptr);
    ~NewCanvasDialog() override;

    // F44: reusa este formulário para "Tamanho do Canvas": preenche o tamanho atual, esconde o
    // fundo inicial e mostra a âncora. Sem reamostragem do desenho.
    void ConfigureForResize(int width, int height, double dpi);

    [[nodiscard]] int CanvasWidth() const noexcept;
    [[nodiscard]] int CanvasHeight() const noexcept;
    [[nodiscard]] double CanvasDpi() const noexcept;
    [[nodiscard]] QColor BackgroundColor() const noexcept;
    [[nodiscard]] CanvasAnchor SelectedAnchor() const noexcept;

private slots:
    void OnPresetChanged(int index);
    void OnSwapDimensions();
    void OnBgColorChanged(int index);
    void OnPickCustomColor();

private:
    std::unique_ptr<Ui::NewCanvasDialog> ui_;
    QComboBox* combo_presets_ = nullptr;
    QSpinBox* spin_width_ = nullptr;
    QSpinBox* spin_height_ = nullptr;
    QSpinBox* spin_dpi_ = nullptr;
    QComboBox* combo_bg_ = nullptr;
    QPushButton* btn_pick_color_ = nullptr;

    QColor custom_bg_color_{255, 255, 255};

    void SetupUI();
};

} // namespace Draw
