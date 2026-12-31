#pragma once

#include <QWidget>
#include <QComboBox>
#include <QSlider>
#include <QLabel>
#include <QAbstractButton>
#include <QCheckBox>
#include <QToolButton>
#include <QPushButton>
#include "../../core/layers/layer.hpp"

namespace Draw {

// Barra superior de propriedades da camada ativa (Blend Mode, Opacidade, Trava Alfa, Recorte, Efeito Cor da Camada)
class LayerPropertyBar : public QWidget {
    Q_OBJECT

public:
    // Escolha a mais no seletor de modo quando a camada ativa é uma pasta: ela não isola o conteúdo.
    static constexpr int kPassThroughFolder = -1;

    explicit LayerPropertyBar(QWidget* parent = nullptr);
    ~LayerPropertyBar() override = default;

    void SyncActiveLayer(const Layer* active);
    // Interfaces por zonas: as três travas viram botões, e a cor da camada e o contorno (cor, tamanho e
    // suavização) vão cada um para o seu menu. Sem volta: quem quer a barra de sempre cria outra.
    void UseCleanLook();

signals:
    void blendModeChanged(int mode);   // BlendMode, ou kPassThroughFolder
    void opacityChanged(int value);
    void lockAlphaToggled(bool checked);
    void clippingToggled(bool checked);
    void referenceToggled(bool checked);   // F23c
    void layerColorToggled(bool checked);
    void layerColorChanged(Color32 main_col, Color32 sub_col);
    void borderToggled(bool checked);
    void borderColorChanged(Color32 color);
    void borderWidthChanged(int width_px);
    void borderHardnessChanged(int percent);

private slots:
    void OnBlendIndexChanged(int index);
    void OnOpacitySliderChanged(int value);
    void OnLockAlphaBoxToggled(bool checked);
    void OnClippingBoxToggled(bool checked);
    void OnReferenceBoxToggled(bool checked);
    void OnLayerColorToggled(bool checked);
    void OnPickMainColor();
    void OnPickSubColor();
    void OnBorderToggled(bool checked);
    void OnPickBorderColor();
    void OnBorderWidthChanged(int value);
    void OnBorderHardnessChanged(int value);

private:
    QComboBox* combo_blend_ = nullptr;
    QSlider* slider_opacity_ = nullptr;
    QLabel* label_opacity_name_ = nullptr;
    QLabel* label_opacity_val_ = nullptr;
    QAbstractButton* check_lock_alpha_ = nullptr;   // caixa de marcar ou, no visual limpo, botão
    QAbstractButton* check_clipping_ = nullptr;
    QAbstractButton* check_reference_ = nullptr;
    QToolButton* btn_layer_color_ = nullptr;
    QPushButton* swatch_main_color_ = nullptr;
    QPushButton* swatch_sub_color_ = nullptr;
    QCheckBox* check_border_ = nullptr;
    QPushButton* swatch_border_color_ = nullptr;
    QSlider* slider_border_width_ = nullptr;
    QSlider* slider_border_hardness_ = nullptr;
    QToolButton* menu_layer_color_ = nullptr;   // só no visual limpo, como o de baixo
    QToolButton* menu_border_ = nullptr;

    Color32 cur_main_color_{43, 130, 232, 255};
    Color32 cur_sub_color_{255, 255, 255, 255};
    Color32 cur_border_color_{0, 0, 0, 255};

    void SetupUI();
    void UpdateColorSwatches();
    void SyncBlendCombo(const Layer& active);
    // layer_property_bar_clean.cpp
    [[nodiscard]] QAbstractButton* ReplaceWithChip(QAbstractButton* old);
    [[nodiscard]] QToolButton* MakeEffectMenu(const QString& name, QWidget* content);
    [[nodiscard]] QWidget* MakeLayerColorPage();
    [[nodiscard]] QWidget* MakeBorderPage();
    void SyncEffectMenus();
};

} // namespace Draw
