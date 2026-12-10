#pragma once

#include "../../brush/brush_preset.hpp"
#include <QDialog>
#include <memory>

namespace Ui {
class BrushEditorDialog;
}

namespace Draw {

class BrushParamForm;

// F21c — editor de pincel (layout em brush_editor_dialog.ui). Parâmetros gerados do catálogo (F21a),
// área de teste com o motor real (F21b) e desenho da ponta e da textura (F21d). Mesma interface do
// diálogo antigo: abre com um preset, `exec()`, e `GetPreset()` devolve o editado.
class BrushEditorDialog : public QDialog {
    Q_OBJECT

public:
    explicit BrushEditorDialog(const BrushPreset& preset, QWidget* parent = nullptr);
    ~BrushEditorDialog() override;

    [[nodiscard]] BrushPreset GetPreset() const { return preset_; }
    [[nodiscard]] BrushParamForm* Form() const noexcept { return form_; }   // testes

    // Grava as máscaras desenhadas (PNG em `dir`/tips e `dir`/textures) e atualiza os caminhos do
    // preset. Chamado no Salvar; público para os testes. false = não conseguiu gravar.
    bool SaveDrawnMasks(const QString& config_dir);

protected:
    void accept() override;

private:
    void LoadPreset(const BrushPreset& preset);
    void OnParamsChanged();
    void OnTipChanged();
    void OnTextureChanged();
    void OnRecipeChanged(const TextureRecipe& recipe);
    void OnTipRecipeChanged(const TipRecipe& recipe);
    void PickInkColor();

    std::unique_ptr<Ui::BrushEditorDialog> ui_;
    BrushPreset original_;
    BrushPreset preset_;
    BrushParamForm* form_ = nullptr;
    bool applying_recipe_ = false;   // a textura muda por causa da receita (não é edição à mão)
    bool applying_tip_recipe_ = false;   // idem, a ponta
};

} // namespace Draw
