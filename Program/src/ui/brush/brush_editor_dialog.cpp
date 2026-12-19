#include "brush_editor_dialog.hpp"
#include "brush_icon_options.hpp"
#include "ui_brush_editor_dialog.h"
#include "brush_mask_panel.hpp"
#include "brush_param_form.hpp"
#include "brush_preview_canvas.hpp"
#include "brush_sensors_form.hpp"
#include "brush_stroke_thumbnail.hpp"
#include "brush_texture_qt.hpp"
#include "brush_texture_recipe_form.hpp"
#include "brush_tip_recipe_form.hpp"
#include "../tool_panels/tool_palette.hpp"
#include "../../brush/brush_tip_generators.hpp"
#include "../../brush/brush_manager.hpp"

#include <QColorDialog>
#include <QDateTime>
#include <QImage>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kParamsPaneWidth = 420;
constexpr int kTestPaneWidth = 700;
constexpr int kSimPercent = 100;

} // namespace

BrushEditorDialog::BrushEditorDialog(const BrushPreset& preset, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::BrushEditorDialog>()), original_(preset) {
    ui_->setupUi(this);
    form_ = new BrushParamForm(ui_->paramsContainer);
    auto* layout = new QVBoxLayout(ui_->paramsContainer);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(form_);
    ui_->splitter->setSizes({kParamsPaneWidth, kTestPaneWidth});
    ui_->tipPanel->SetKind(BrushMaskPanel::Kind::Tip);
    ui_->texturePanel->SetKind(BrushMaskPanel::Kind::Texture);
    ui_->buttonBox->button(QDialogButtonBox::Save)->setText(tr("Salvar Pincel"));

    // F40: sub-ferramenta (tópico) e tags. Só as categorias que hospedam presets na paleta.
    for (ToolCategory cat : {ToolCategory::Pen, ToolCategory::Pencil, ToolCategory::Brush,
                             ToolCategory::Airbrush, ToolCategory::Blend, ToolCategory::Eraser}) {
        ui_->comboToolCategory->addItem(tr(ToolCategoryShortName(cat)), static_cast<int>(cat));
    }
    connect(ui_->comboToolCategory, &QComboBox::currentIndexChanged, this, [this](int) {
        preset_.tool_category = static_cast<ToolCategory>(ui_->comboToolCategory->currentData().toInt());
    });
    connect(ui_->editTags, &QLineEdit::textEdited, this,
            [this](const QString& text) { preset_.tags = ParseBrushTags(text.toStdString()); });

    // F34b: ícone de identificação opcional, só na paleta (não muda o traço).
    ui_->comboIcon->addItem(tr("Sem ícone (amostra do traço)"), QString());
    for (const auto& option : kBrushIconOptions) {
        ui_->comboIcon->addItem(QString::fromUtf8(option.label), QString::fromLatin1(option.key));
    }
    connect(ui_->comboIcon, &QComboBox::currentIndexChanged, this, [this](int) {
        preset_.icon_key = ui_->comboIcon->currentData().toString().toStdString();
    });

    connect(form_, &BrushParamForm::paramsChanged, this, &BrushEditorDialog::OnParamsChanged);
    connect(ui_->editSearch, &QLineEdit::textChanged, form_, &BrushParamForm::SetFilter);
    connect(ui_->editName, &QLineEdit::textEdited, this, [this](const QString& t) { preset_.name = t.toStdString(); });
    connect(ui_->editCategory, &QLineEdit::textEdited, this,
            [this](const QString& t) { preset_.category = t.toStdString(); });
    connect(ui_->tipPanel, &BrushMaskPanel::maskChanged, this, &BrushEditorDialog::OnTipChanged);
    connect(ui_->texturePanel, &BrushMaskPanel::maskChanged, this, &BrushEditorDialog::OnTextureChanged);
    connect(ui_->textureRecipe, &BrushTextureRecipeForm::recipeChanged, this, &BrushEditorDialog::OnRecipeChanged);
    connect(ui_->tipRecipe, &BrushTipRecipeForm::recipeChanged, this, &BrushEditorDialog::OnTipRecipeChanged);
    connect(ui_->sensorsForm, &BrushSensorsForm::sensorsChanged, this, [this](const std::vector<SensorLink>& links) {
        preset_.params.sensors = links;
        if (!comparing_) {
            ui_->preview->SetParams(preset_.params);
        }
        ui_->thumbnail->SetParams(preset_.params);
    });
    connect(ui_->comboBackground, &QComboBox::currentIndexChanged, this, [this](int index) {
        ui_->preview->SetBackground(static_cast<BrushPreviewCanvas::Background>(index));
    });
    connect(ui_->btnClearTest, &QPushButton::clicked, ui_->preview, &BrushPreviewCanvas::Clear);
    connect(ui_->btnRepeatStroke, &QPushButton::clicked, ui_->preview, &BrushPreviewCanvas::RepeatLastStroke);
    connect(ui_->btnInkColor, &QPushButton::clicked, this, &BrushEditorDialog::PickInkColor);
    connect(ui_->btnRestore, &QPushButton::clicked, this, [this]() {
        duplicated_ = false;
        ui_->btnDuplicate->setEnabled(true);
        ui_->btnDuplicate->setText(tr("Duplicar"));
        LoadPreset(original_);
    });
    connect(ui_->btnDuplicate, &QPushButton::clicked, this, &BrushEditorDialog::OnDuplicate);
    connect(ui_->btnCompareSaved, &QPushButton::toggled, this, &BrushEditorDialog::OnCompareToggled);
    connect(ui_->sliderSimPressure, &QSlider::valueChanged, this, [this](int value) {
        ui_->preview->SetSimulatedPressure(static_cast<double>(value) / kSimPercent);
        ui_->labelSimPressureValue->setText(QString("%1%").arg(value));
    });
    connect(ui_->sliderSimTilt, &QSlider::valueChanged, this, [this](int value) {
        ui_->preview->SetSimulatedTiltDegrees(value);
        ui_->labelSimTiltValue->setText(QString("%1°").arg(value));
    });
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &BrushEditorDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    LoadPreset(preset);
    BuildPanelTab();
}

BrushEditorDialog::~BrushEditorDialog() = default;

BrushPreviewCanvas* BrushEditorDialog::Preview() const noexcept {
    return ui_->preview;
}

void BrushEditorDialog::SetSelectionSource(BrushSelectionSource source) {
    ui_->tipPanel->SetSelectionSource(source);
    ui_->texturePanel->SetSelectionSource(source);
}
void BrushEditorDialog::LoadPreset(const BrushPreset& preset) {
    preset_ = preset;
    setWindowTitle(tr("Editor de Pincel - %1").arg(QString::fromStdString(preset.name)));
    ui_->editName->setText(QString::fromStdString(preset.name));
    ui_->editCategory->setText(QString::fromStdString(preset.category));
    {
        const QSignalBlocker block(ui_->comboToolCategory);
        const int topic_idx =
            ui_->comboToolCategory->findData(static_cast<int>(preset.tool_category));
        ui_->comboToolCategory->setCurrentIndex(topic_idx >= 0 ? topic_idx : 0);
    }
    ui_->editTags->setText(QString::fromStdString(JoinBrushTags(preset.tags)));
    {
        const QSignalBlocker block(ui_->comboIcon);
        const int icon_idx = ui_->comboIcon->findData(QString::fromStdString(preset.icon_key));
        ui_->comboIcon->setCurrentIndex(icon_idx >= 0 ? icon_idx : 0);
    }
    form_->SetParams(preset.params);
    ui_->tipPanel->Load(preset.params.custom_tip, preset.params.tip_frames);
    ui_->tipRecipe->SetRecipe(preset.tip_recipe);
    ui_->texturePanel->Load(preset.params.texture);
    ui_->textureRecipe->SetRecipe(preset.texture_recipe);
    ui_->sensorsForm->SetSensors(preset.params.sensors);
    ui_->preview->SetParams(preset_.params);
    ui_->preview->Clear();
    ui_->thumbnail->SetParams(preset_.params);
    SyncPanelChecks();
}

void BrushEditorDialog::OnParamsChanged() {
    // Só os escalares vêm do formulário; ponta, quadros e textura ficam como estão.
    const BrushParams& edited = form_->Params();
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if ((desc.stores & kStorePresetJson) != 0) {
            desc.set(preset_.params, desc.get(edited));
        }
    }
    if (!comparing_) {
        ui_->preview->SetParams(preset_.params);
    }
    ui_->thumbnail->SetParams(preset_.params);
}

void BrushEditorDialog::OnTipRecipeChanged(const TipRecipe& recipe) {
    preset_.tip_recipe = recipe;
    if (recipe.source != TipSource::Procedural) {
        return;   // fixa: a ponta fica como está
    }
    std::vector<std::shared_ptr<BrushTip>> frames;
    for (int i = 0; i < std::clamp(recipe.frames, 1, kMaxTipRecipeFrames); ++i) {
        frames.push_back(BrushTip::FromMask(recipe.size, recipe.size, GenerateProceduralTip(recipe, i),
                                            preset_.name + " (gerada)"));
    }
    applying_tip_recipe_ = true;
    ui_->tipPanel->ReplaceFrames(frames);
    applying_tip_recipe_ = false;
}

void BrushEditorDialog::OnTipChanged() {
    if (!applying_tip_recipe_ && preset_.tip_recipe.source != TipSource::Baked) {
        // Pintada, importada ou trocada à mão: a receita não descreve mais a ponta.
        preset_.tip_recipe.source = TipSource::Baked;
        ui_->tipRecipe->SetRecipe(preset_.tip_recipe);
    }
    preset_.params.custom_tip = ui_->tipPanel->CurrentTip(preset_.name + " (ponta)");
    // Quadros (ponta animada): 2 ou mais; o 1º é a própria ponta. Os caminhos saem no Salvar.
    preset_.params.tip_frames = ui_->tipPanel->CurrentFrames(preset_.name + " (quadro)");
    preset_.tip_frame_paths.clear();
    if (!preset_.params.custom_tip) {
        preset_.tip_image_path.clear();
    }
    if (!comparing_) {
        ui_->preview->SetParams(preset_.params);
    }
    ui_->thumbnail->SetParams(preset_.params);
}

void BrushEditorDialog::OnRecipeChanged(const TextureRecipe& recipe) {
    preset_.texture_recipe = recipe;
    if (recipe.source == TextureSource::Baked) {
        return;   // fixa: a máscara fica como está
    }
    std::shared_ptr<BrushTip> texture = TextureFromRecipe(recipe);
    if (!texture) {
        return;
    }
    applying_recipe_ = true;
    ui_->texturePanel->ReplaceMask(texture);
    applying_recipe_ = false;
}

void BrushEditorDialog::OnTextureChanged() {
    if (!applying_recipe_ && preset_.texture_recipe.source != TextureSource::Baked) {
        // Pintada, importada ou tirada à mão: a receita não descreve mais a máscara.
        preset_.texture_recipe.source = TextureSource::Baked;
        ui_->textureRecipe->SetRecipe(preset_.texture_recipe);
    }
    preset_.params.texture = ui_->texturePanel->CurrentTip(preset_.name + " (textura)");
    if (!preset_.params.texture) {
        preset_.texture_path.clear();
    } else if (preset_.params.texture_strength <= 0) {
        // Textura nova começa visível (como no "Importar Textura" antigo).
        BrushParams shown = form_->Params();
        shown.texture_strength = 1;
        form_->SetParams(shown);
        preset_.params.texture_strength = 1;
    }
    if (!comparing_) {
        ui_->preview->SetParams(preset_.params);
    }
    ui_->thumbnail->SetParams(preset_.params);
}

void BrushEditorDialog::PickInkColor() {
    const QColor color = QColorDialog::getColor(Qt::black, this, tr("Cor da tinta do teste"));
    if (color.isValid()) {
        ui_->preview->SetInkColor(Color32(color.red(), color.green(), color.blue(), color.alpha()));
        ui_->thumbnail->SetInkColor(Color32(color.red(), color.green(), color.blue(), color.alpha()));
    }
}

void BrushEditorDialog::OnDuplicate() {
    if (duplicated_) {
        return;
    }
    duplicated_ = true;
    const std::string base = preset_.id.empty() ? original_.id : preset_.id;
    preset_.id = base + "_copia_" + std::to_string(QDateTime::currentMSecsSinceEpoch());
    preset_.name += " (Cópia)";
    preset_.is_builtin = false;
    ui_->editName->setText(QString::fromStdString(preset_.name));
    setWindowTitle(tr("Editor de Pincel - %1").arg(QString::fromStdString(preset_.name)));
    ui_->btnDuplicate->setText(tr("Duplicando..."));
    ui_->btnDuplicate->setEnabled(false);
}

void BrushEditorDialog::OnCompareToggled(bool on) {
    comparing_ = on;
    if (ui_->preview->LastStroke().empty()) {
        return;
    }
    ui_->preview->SetParams(on ? original_.params : preset_.params);
    ui_->preview->RepeatLastStroke();
}

// F21c: lista de controles do painel da ferramenta; desmarcado = escondido neste pincel.
void BrushEditorDialog::BuildPanelTab() {
    auto* tab = new QWidget(ui_->rightTabs);
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(6, 6, 6, 6);
    auto* hint = new QLabel(tr("Controles visíveis no painel da ferramenta quando este pincel está ativo:"), tab);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    for (BrushParamId pid : ToolPanelParamIds()) {
        auto* check = new QCheckBox(QString::fromStdString(std::string(BrushParam(pid).label)), tab);
        check->setObjectName(QStringLiteral("panelCheck_%1").arg(static_cast<int>(pid)));
        const auto hidden_it =
            std::find(preset_.tool_panel_hidden.begin(), preset_.tool_panel_hidden.end(), pid);
        check->setChecked(hidden_it == preset_.tool_panel_hidden.end());
        connect(check, &QCheckBox::toggled, this, [this, pid](bool shown) {
            auto& hidden = preset_.tool_panel_hidden;
            const auto it = std::find(hidden.begin(), hidden.end(), pid);
            if (shown && it != hidden.end()) {
                hidden.erase(it);
            } else if (!shown && it == hidden.end()) {
                hidden.push_back(pid);
            }
        });
        panel_checks_.push_back({pid, check});
        layout->addWidget(check);
    }
    layout->addStretch(1);
    ui_->rightTabs->addTab(tab, tr("Painel"));
}

void BrushEditorDialog::SyncPanelChecks() {
    for (auto& [pid, check] : panel_checks_) {
        if (!check) {
            continue;
        }
        const bool shown =
            std::find(preset_.tool_panel_hidden.begin(), preset_.tool_panel_hidden.end(), pid) ==
            preset_.tool_panel_hidden.end();
        const QSignalBlocker block(check);   // não é edição à mão
        check->setChecked(shown);
    }
}

void BrushEditorDialog::ForgetMaskFiles() {
    // F21i: a ponta e a textura desenhadas ficam só no preset (o .drawbrush as guarda). Um caminho
    // antigo apontaria para a imagem de antes da edição.
    if (ui_->tipPanel->IsEdited()) {
        preset_.tip_image_path.clear();
        preset_.tip_frame_paths.clear();
    }
    if (ui_->texturePanel->IsEdited()) {
        preset_.texture_path.clear();
    }
}

void BrushEditorDialog::accept() {
    // F40: garante que o que está nos campos de organização vale mesmo sem sinal de edição.
    preset_.tool_category = static_cast<ToolCategory>(ui_->comboToolCategory->currentData().toInt());
    preset_.tags = ParseBrushTags(ui_->editTags->text().toStdString());
    preset_.icon_key = ui_->comboIcon->currentData().toString().toStdString();
    ForgetMaskFiles();
    QDialog::accept();
}

} // namespace Draw
