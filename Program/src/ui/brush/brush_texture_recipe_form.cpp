#include "brush_texture_recipe_form.hpp"
#include "ui_brush_texture_recipe.h"
#include "../common/ui_text.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QRandomGenerator>

namespace Draw {

namespace {

constexpr int kSizes[] = {128, 256, 512};
constexpr double kMinScale = static_cast<double>(1) / 10;
constexpr double kMaxScale = 8;
constexpr double kScaleStep = static_cast<double>(1) / 20;
constexpr double kMaxBrightness = 1;
constexpr double kMaxContrast = 4;
constexpr double kAdjustStep = static_cast<double>(1) / 20;
constexpr int kMaxCutoff = 255;
constexpr int kMaxSeed = 999999;

} // namespace

BrushTextureRecipeForm::BrushTextureRecipeForm(QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::BrushTextureRecipeForm>()) {
    ui_->setupUi(this);
    ui_->spinDetail->setRange(kMinProceduralDetail, kMaxProceduralDetail);
    ui_->spinSeed->setRange(0, kMaxSeed);
    ui_->spinScale->setRange(kMinScale, kMaxScale);
    ui_->spinScale->setSingleStep(kScaleStep);
    ui_->spinBrightness->setRange(-kMaxBrightness, kMaxBrightness);
    ui_->spinBrightness->setSingleStep(kAdjustStep);
    ui_->spinContrast->setRange(0, kMaxContrast);
    ui_->spinContrast->setSingleStep(kAdjustStep);
    ui_->spinCutoffLeft->setRange(0, kMaxCutoff);
    ui_->spinCutoffRight->setRange(0, kMaxCutoff);
    for (int i = 0; i < ui_->comboSize->count(); ++i) {
        ui_->comboSize->setItemData(i, kSizes[i]);
    }

    const auto changed = [this]() { ReadControls(); };
    connect(ui_->comboSource, &QComboBox::currentIndexChanged, this, changed);
    connect(ui_->comboSize, &QComboBox::currentIndexChanged, this, changed);
    connect(ui_->comboCutoff, &QComboBox::currentIndexChanged, this, changed);
    connect(ui_->spinDetail, &QSpinBox::valueChanged, this, changed);
    connect(ui_->spinSeed, &QSpinBox::valueChanged, this, changed);
    connect(ui_->spinCutoffLeft, &QSpinBox::valueChanged, this, changed);
    connect(ui_->spinCutoffRight, &QSpinBox::valueChanged, this, changed);
    connect(ui_->spinScale, &QDoubleSpinBox::valueChanged, this, changed);
    connect(ui_->spinBrightness, &QDoubleSpinBox::valueChanged, this, changed);
    connect(ui_->spinContrast, &QDoubleSpinBox::valueChanged, this, changed);
    connect(ui_->checkInvert, &QCheckBox::toggled, this, changed);
    connect(ui_->btnNewSeed, &QPushButton::clicked, this, [this]() {
        ui_->spinSeed->setValue(static_cast<int>(QRandomGenerator::global()->bounded(kMaxSeed)));
    });
    connect(ui_->btnPickImage, &QPushButton::clicked, this, &BrushTextureRecipeForm::PickImage);
    // F40d: a biblioteca compartilhada de texturas.
    auto* btn_library = new QPushButton(UiText::tr("Da biblioteca..."), this);
    connect(btn_library, &QPushButton::clicked, this, &BrushTextureRecipeForm::libraryRequested);
    ui_->recipeLayout->insertWidget(0, btn_library);
    ShowRecipe();
}

BrushTextureRecipeForm::~BrushTextureRecipeForm() = default;

void BrushTextureRecipeForm::SetRecipe(const TextureRecipe& recipe) {
    recipe_ = recipe;
    ShowRecipe();
}

void BrushTextureRecipeForm::ShowRecipe() {
    loading_ = true;
    ui_->comboSource->setCurrentIndex(static_cast<int>(recipe_.source));
    ui_->comboSize->setCurrentIndex(std::max(0, ui_->comboSize->findData(recipe_.size)));
    ui_->spinDetail->setValue(recipe_.detail);
    ui_->spinSeed->setValue(static_cast<int>(recipe_.seed));
    ui_->spinScale->setValue(recipe_.scale);
    ui_->spinBrightness->setValue(recipe_.brightness);
    ui_->spinContrast->setValue(recipe_.contrast);
    ui_->checkInvert->setChecked(recipe_.invert);
    ui_->comboCutoff->setCurrentIndex(recipe_.cutoff_policy);
    ui_->spinCutoffLeft->setValue(recipe_.cutoff_left);
    ui_->spinCutoffRight->setValue(recipe_.cutoff_right);
    ui_->btnPickImage->setToolTip(QString::fromStdString(recipe_.image_path));
    loading_ = false;
    UpdateEnabled();
}

void BrushTextureRecipeForm::ReadControls() {
    if (loading_) {
        return;
    }
    recipe_.source = static_cast<TextureSource>(ui_->comboSource->currentIndex());
    recipe_.size = ui_->comboSize->currentData().toInt();
    recipe_.detail = ui_->spinDetail->value();
    recipe_.seed = static_cast<uint32_t>(ui_->spinSeed->value());
    recipe_.scale = ui_->spinScale->value();
    recipe_.brightness = ui_->spinBrightness->value();
    recipe_.contrast = ui_->spinContrast->value();
    recipe_.invert = ui_->checkInvert->isChecked();
    recipe_.cutoff_policy = ui_->comboCutoff->currentIndex();
    recipe_.cutoff_left = ui_->spinCutoffLeft->value();
    recipe_.cutoff_right = ui_->spinCutoffRight->value();
    UpdateEnabled();
    if (recipe_.source == TextureSource::Image && recipe_.image_path.empty()) {
        PickImage();   // escolheu "Imagem" sem imagem: pede uma
        return;
    }
    emit recipeChanged(recipe_);
}

void BrushTextureRecipeForm::UpdateEnabled() {
    const bool procedural = recipe_.source != TextureSource::Baked && recipe_.source != TextureSource::Image;
    const bool image = recipe_.source == TextureSource::Image;
    const bool adjustable = recipe_.source != TextureSource::Baked;
    for (QWidget* w : {static_cast<QWidget*>(ui_->comboSize), static_cast<QWidget*>(ui_->spinDetail),
                       static_cast<QWidget*>(ui_->seedRow)}) {
        w->setEnabled(procedural);
    }
    ui_->btnPickImage->setEnabled(image);
    ui_->spinScale->setEnabled(image);
    for (QWidget* w : {static_cast<QWidget*>(ui_->spinBrightness), static_cast<QWidget*>(ui_->spinContrast),
                       static_cast<QWidget*>(ui_->checkInvert), static_cast<QWidget*>(ui_->comboCutoff),
                       static_cast<QWidget*>(ui_->cutoffRow)}) {
        w->setEnabled(adjustable);
    }
    ui_->cutoffRow->setEnabled(adjustable && recipe_.cutoff_policy != 0);
}

void BrushTextureRecipeForm::PickImage() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Imagem da textura"), {},
                                                      tr("Imagens (*.png *.jpg *.jpeg *.bmp);;Todos (*)"));
    if (path.isEmpty()) {
        return;
    }
    recipe_.image_path = path.toStdString();
    ui_->btnPickImage->setToolTip(path);
    emit recipeChanged(recipe_);
}

} // namespace Draw
