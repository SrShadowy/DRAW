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
class ShortcutRegistry;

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
    // F34f: atalhos vigentes do programa, para recusar conflito (nullptr = os de fábrica).
    void SetShortcutRegistry(const ShortcutRegistry* registry) noexcept { shortcut_registry_ = registry; }
    // F21c: controles escolhidos para NÃO aparecer no painel da ferramenta neste pincel.
    [[nodiscard]] std::vector<BrushParamId> ToolPanelHidden() const { return preset_.tool_panel_hidden; }

    // F21i: a ponta e a textura desenhadas ficam só no preset (nada de PNG); esquece os caminhos
    // antigos das que foram editadas. Chamado no Salvar; público para os testes.
    void ForgetMaskFiles();

protected:
    void accept() override;

private:
    void LoadPreset(const BrushPreset& preset);
    void OnParamsChanged();
    void OnTipChanged();
    void OnTextureChanged();
    void OnRecipeChanged(const TextureRecipe& recipe);
    void OnPickLibraryTexture();   // F40d
    void OnTipRecipeChanged(const TipRecipe& recipe);
    void OnIconChanged();
    void SyncIconCombo();
    void PickIconImage();
    void DrawIconImage();
    // F34f: valida o atalho do pincel (único e não reservado) e grava no preset.
    [[nodiscard]] bool ApplyToolbarShortcut();
    void PickInkColor();
    void OnDuplicate();
    void OnCompareToggled(bool on);
    void BuildPanelTab();
    void SyncPanelChecks();

    std::unique_ptr<Ui::BrushEditorDialog> ui_;
    BrushPreset original_;
    BrushPreset preset_;
    BrushParamForm* form_ = nullptr;
    const ShortcutRegistry* shortcut_registry_ = nullptr;
    bool applying_recipe_ = false;   // a textura muda por causa da receita (não é edição à mão)
    bool applying_library_texture_ = false;   // F40d: textura vinda da biblioteca
    bool applying_tip_recipe_ = false;   // idem, a ponta
    bool duplicated_ = false;   // F21c: salvar como novo (AddPreset)
    bool comparing_ = false;    // F21c: prévia mostra o traço com os parâmetros salvos
    std::vector<std::pair<BrushParamId, QCheckBox*>> panel_checks_;   // F21c: aba "Painel"
};

} // namespace Draw
