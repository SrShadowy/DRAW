#pragma once

#include "../../brush/brush_preset.hpp"
#include "brush_selection_source.hpp"
#include <QCheckBox>
#include <QDialog>
#include <memory>
#include <utility>
#include <vector>

namespace Ui {
class BrushEditorDialog;
}

namespace Draw {

class BrushParamForm;
class BrushPreviewCanvas;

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
    // F21c: "Duplicar" foi usado — a paleta deve acrescentar um preset novo em vez de sobrescrever.
    [[nodiscard]] bool Duplicated() const noexcept { return duplicated_; }
    // F21c: "Ver original" está ligado (a área de teste mostra o traço com os parâmetros salvos).
    [[nodiscard]] bool IsComparingSaved() const noexcept { return comparing_; }
    [[nodiscard]] BrushPreviewCanvas* Preview() const noexcept;   // testes
    // F21d: "Da seleção" nas abas Ponta/Textura (vazio = botão desabilitado).
    void SetSelectionSource(BrushSelectionSource source);
    // F21c: controles escolhidos para NÃO aparecer no painel da ferramenta neste pincel.
    [[nodiscard]] std::vector<BrushParamId> ToolPanelHidden() const { return preset_.tool_panel_hidden; }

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
    void OnDuplicate();
    void OnCompareToggled(bool on);
    void BuildPanelTab();
    void SyncPanelChecks();

    std::unique_ptr<Ui::BrushEditorDialog> ui_;
    BrushPreset original_;
    BrushPreset preset_;
    BrushParamForm* form_ = nullptr;
    bool applying_recipe_ = false;   // a textura muda por causa da receita (não é edição à mão)
    bool applying_tip_recipe_ = false;   // idem, a ponta
    bool duplicated_ = false;   // F21c: salvar como novo (AddPreset)
    bool comparing_ = false;    // F21c: prévia mostra o traço com os parâmetros salvos
    std::vector<std::pair<BrushParamId, QCheckBox*>> panel_checks_;   // F21c: aba "Painel"
};

} // namespace Draw
