#pragma once

#include <QDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QColor>
#include <QImage>
#include <QSize>
#include <memory>
#include "../../core/canvas/canvas.hpp"
#include "../../tools/sheet_guides.hpp"
#include <vector>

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
    // fundo inicial e mostra a âncora, a trava de proporção e a prévia (F44c). Sem reamostragem.
    void ConfigureForResize(int width, int height, double dpi);
    // O desenho que aparece na prévia (sem ele, só as folhas).
    void SetPreviewDocument(const QImage& thumbnail, const QColor& paper);

    // F41i: modelos de margem salvos pela pessoa, depois dos de fábrica.
    void SetMarginTemplates(const std::vector<MarginTemplate>& own);
    [[nodiscard]] SheetMargins Margins() const;   // vazias = sem margem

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

    std::vector<MarginTemplate> own_margins_;
    QColor custom_bg_color_{255, 255, 255};

    QSize original_size_;   // só ao redimensionar
    QSize ratio_;           // largura : altura presas; vazio = trava desligada

    void SetupUI();
    void SetupButtons(const QString& action);
    void KeepPresetHonest();
    void UpdateSheet();
    void SetDimensions(int width, int height);   // as duas de uma vez, sem a trava mexer
    void OnWidthChanged(int width);
    void OnHeightChanged(int height);
    void OnLockRatioToggled(bool locked);
    void UpdatePreview();
};

} // namespace Draw
