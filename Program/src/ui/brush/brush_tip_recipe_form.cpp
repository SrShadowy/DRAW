#include "brush_tip_recipe_form.hpp"
#include "ui_brush_tip_recipe.h"

#include <QRandomGenerator>
#include <cmath>

namespace Draw {

namespace {

constexpr int kSizes[] = {64, 128, 256};
constexpr double kPercent = 100;
constexpr int kMinRatioPercent = 5;
constexpr int kMaxSeed = 999999;

int ToPercent(double v) {
    return static_cast<int>(std::lround(v * kPercent));
}

} // namespace

BrushTipRecipeForm::BrushTipRecipeForm(QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::BrushTipRecipeForm>()) {
    ui_->setupUi(this);
    ui_->spinRatio->setRange(kMinRatioPercent, static_cast<int>(kPercent));
    for (QSpinBox* s : {ui_->spinHardnessH, ui_->spinHardnessV, ui_->spinRandomness, ui_->spinDensity}) {
        s->setRange(0, static_cast<int>(kPercent));
    }
    ui_->spinSpikes->setRange(kMinTipSpikes, kMaxTipSpikes);
    ui_->spinFrames->setRange(1, kMaxTipRecipeFrames);
    ui_->spinTipSeed->setRange(0, kMaxSeed);
    for (int i = 0; i < ui_->comboTipSize->count(); ++i) {
        ui_->comboTipSize->setItemData(i, kSizes[i]);
    }
    const auto changed = [this]() { ReadControls(); };
    connect(ui_->comboTipSource, &QComboBox::currentIndexChanged, this, changed);
    connect(ui_->comboShape, &QComboBox::currentIndexChanged, this, changed);
    connect(ui_->comboTipSize, &QComboBox::currentIndexChanged, this, changed);
    for (QSpinBox* s : {ui_->spinRatio, ui_->spinHardnessH, ui_->spinHardnessV, ui_->spinRandomness,
                        ui_->spinDensity, ui_->spinSpikes, ui_->spinFrames, ui_->spinTipSeed}) {
        connect(s, &QSpinBox::valueChanged, this, changed);
    }
    connect(ui_->btnTipNewSeed, &QPushButton::clicked, this, [this]() {
        ui_->spinTipSeed->setValue(static_cast<int>(QRandomGenerator::global()->bounded(kMaxSeed)));
    });
    ShowRecipe();
}

BrushTipRecipeForm::~BrushTipRecipeForm() = default;

void BrushTipRecipeForm::SetRecipe(const TipRecipe& recipe) {
    recipe_ = recipe;
    ShowRecipe();
}

void BrushTipRecipeForm::ShowRecipe() {
    loading_ = true;
    ui_->comboTipSource->setCurrentIndex(static_cast<int>(recipe_.source));
    ui_->comboShape->setCurrentIndex(static_cast<int>(recipe_.shape));
    ui_->comboTipSize->setCurrentIndex(std::max(0, ui_->comboTipSize->findData(recipe_.size)));
    ui_->spinRatio->setValue(ToPercent(recipe_.ratio));
    ui_->spinHardnessH->setValue(ToPercent(recipe_.hardness_h));
    ui_->spinHardnessV->setValue(ToPercent(recipe_.hardness_v));
    ui_->spinRandomness->setValue(ToPercent(recipe_.randomness));
    ui_->spinDensity->setValue(ToPercent(recipe_.density));
    ui_->spinSpikes->setValue(recipe_.spikes);
    ui_->spinFrames->setValue(recipe_.frames);
    ui_->spinTipSeed->setValue(static_cast<int>(recipe_.seed));
    const bool on = recipe_.source == TipSource::Procedural;
    for (QWidget* w : findChildren<QWidget*>()) {
        if (w != ui_->comboTipSource && w != ui_->labelTipSource && w != ui_->tipRecipeBox) {
            w->setEnabled(on);
        }
    }
    loading_ = false;
}

void BrushTipRecipeForm::ReadControls() {
    if (loading_) {
        return;
    }
    recipe_.source = static_cast<TipSource>(ui_->comboTipSource->currentIndex());
    recipe_.shape = static_cast<TipShape>(ui_->comboShape->currentIndex());
    recipe_.size = ui_->comboTipSize->currentData().toInt();
    recipe_.ratio = ui_->spinRatio->value() / kPercent;
    recipe_.hardness_h = ui_->spinHardnessH->value() / kPercent;
    recipe_.hardness_v = ui_->spinHardnessV->value() / kPercent;
    recipe_.randomness = ui_->spinRandomness->value() / kPercent;
    recipe_.density = ui_->spinDensity->value() / kPercent;
    recipe_.spikes = ui_->spinSpikes->value();
    recipe_.frames = ui_->spinFrames->value();
    recipe_.seed = static_cast<uint32_t>(ui_->spinTipSeed->value());
    ShowRecipe();   // liga/desliga os campos conforme a fonte
    emit recipeChanged(recipe_);
}

} // namespace Draw
