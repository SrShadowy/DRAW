#pragma once

#include "../../brush/texture_recipe.hpp"
#include <QWidget>
#include <memory>

namespace Ui {
class BrushTextureRecipeForm;
}

namespace Draw {

// Editor de pincel, bloco 2 — "Gerar textura" (layout em brush_texture_recipe.ui): fonte (fixa,
// imagem ajustável ou procedural), tamanho, detalhe, semente e os ajustes do padrão. Cada mudança
// emite a receita nova; quem a recebe refaz a textura ao vivo.
class BrushTextureRecipeForm : public QWidget {
    Q_OBJECT

public:
    explicit BrushTextureRecipeForm(QWidget* parent = nullptr);
    ~BrushTextureRecipeForm() override;

    void SetRecipe(const TextureRecipe& recipe);   // não emite
    [[nodiscard]] const TextureRecipe& Recipe() const noexcept { return recipe_; }

signals:
    void recipeChanged(const TextureRecipe& recipe);
    void libraryRequested();   // F40d: escolher uma textura da biblioteca

private:
    void ReadControls();
    void ShowRecipe();
    void UpdateEnabled();
    void PickImage();

    std::unique_ptr<Ui::BrushTextureRecipeForm> ui_;
    TextureRecipe recipe_;
    bool loading_ = false;
};

} // namespace Draw
