#pragma once

#include "../../brush/tip_recipe.hpp"
#include <QWidget>
#include <memory>

namespace Ui {
class BrushTipRecipeForm;
}

namespace Draw {

// Editor de pincel, bloco 3 — "Gerar ponta" (layout em brush_tip_recipe.ui): forma, proporção, dureza
// horizontal e vertical, pontas, aleatoriedade, densidade, semente e quadros. Cada mudança emite a
// receita nova; quem a recebe refaz a ponta ao vivo.
class BrushTipRecipeForm : public QWidget {
    Q_OBJECT

public:
    explicit BrushTipRecipeForm(QWidget* parent = nullptr);
    ~BrushTipRecipeForm() override;

    void SetRecipe(const TipRecipe& recipe);   // não emite
    [[nodiscard]] const TipRecipe& Recipe() const noexcept { return recipe_; }

signals:
    void recipeChanged(const TipRecipe& recipe);

private:
    void ReadControls();
    void ShowRecipe();

    std::unique_ptr<Ui::BrushTipRecipeForm> ui_;
    TipRecipe recipe_;
    bool loading_ = false;
};

} // namespace Draw
