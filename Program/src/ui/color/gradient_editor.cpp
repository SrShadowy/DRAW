#include "gradient_editor.hpp"
#include "gradient_bar.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../common/ui_text.hpp"

#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr QSize kSwatchSize(48, 14);
constexpr QSize kColorIconSize(28, 14);
constexpr int kPercent = 100;
constexpr double kPositionPerPercent = static_cast<double>(kGradientPositionMax) / kPercent;

template <typename Presets>
int IndexOf(const Presets& presets, const GradientPreset& wanted) {
    const auto found = std::find(presets.begin(), presets.end(), wanted);
    return found == presets.end() ? -1 : static_cast<int>(found - presets.begin());
}

template <typename Presets>
int IndexOfName(const Presets& presets, const std::string& name) {
    const auto found = std::find_if(presets.begin(), presets.end(),
                                    [&](const GradientPreset& preset) { return preset.name == name; });
    return found == presets.end() ? -1 : static_cast<int>(found - presets.begin());
}

std::string NameThatFits(QString name) {
    name = name.trimmed();
    while (static_cast<size_t>(name.toUtf8().size()) > kMaxGradientNameBytes) {
        name.chop(1);
    }
    return name.toStdString();
}

} // namespace

GradientEditor::GradientEditor(QWidget* parent) : QWidget(parent) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(panel_m.size_preset_spacing_px, panel_m.panel_margin_px,
                               panel_m.size_preset_spacing_px, panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);
    auto* title = new QLabel(UiText::tr("Propriedades [Gradiente]"), this);
    LiveTheme::Style(*title, []() { return ThemeProject::ToolPanelTheme::MoveTitleStyle(); });
    layout->addWidget(title);

    auto* type_row = new QHBoxLayout();
    type_row->addWidget(new QLabel(UiText::tr("Formato:"), this));
    type_ = new QComboBox(this);
    type_->addItem(UiText::tr("Linear"), static_cast<int>(GradientType::Linear));
    type_->addItem(UiText::tr("Radial"), static_cast<int>(GradientType::Radial));
    type_->setToolTip(UiText::tr("Linear: do começo ao fim do arraste.\n"
                      "Radial: em círculo, a partir de onde o arraste começa."));
    type_row->addWidget(type_, 1);
    layout->addLayout(type_row);

    presets_ = new QComboBox(this);
    presets_->setIconSize(kSwatchSize);
    presets_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    layout->addWidget(presets_);
    auto* preset_row = new QHBoxLayout();
    auto* save = new QPushButton(UiText::tr("Salvar…"), this);
    save->setToolTip(UiText::tr("Guarda o degradê em uso na lista."));
    delete_ = new QPushButton(UiText::tr("Apagar"), this);
    delete_->setToolTip(UiText::tr("Tira da lista o preset escolhido. Os de fábrica não saem."));
    preset_row->addWidget(save);
    preset_row->addWidget(delete_);
    layout->addLayout(preset_row);

    bar_ = new GradientBar(this);
    layout->addWidget(bar_);

    auto* grid = new QGridLayout();
    grid->addWidget(new QLabel(UiText::tr("Cor:"), this), 0, 0);
    auto* color_row = new QHBoxLayout();
    source_ = new QComboBox(this);
    source_->addItem(UiText::tr("Própria"), static_cast<int>(GradientColorSource::Fixed));
    source_->addItem(UiText::tr("Principal"), static_cast<int>(GradientColorSource::Primary));
    source_->addItem(UiText::tr("Secundária"), static_cast<int>(GradientColorSource::Secondary));
    source_->setToolTip(UiText::tr("Principal e Secundária acompanham as cores do seletor."));
    color_ = new QPushButton(this);
    color_->setIconSize(kColorIconSize);
    color_->setToolTip(UiText::tr("Escolher a cor deste ponto."));
    color_row->addWidget(source_, 1);
    color_row->addWidget(color_);
    grid->addLayout(color_row, 0, 1);
    grid->addWidget(new QLabel(UiText::tr("Posição:"), this), 1, 0);
    position_ = new QDoubleSpinBox(this);
    position_->setRange(0, kPercent);
    position_->setDecimals(1);
    position_->setSuffix(" %");
    position_->setKeyboardTracking(false);   // "50" não passa por 5: a parada pularia para trás das outras
    grid->addWidget(position_, 1, 1);
    grid->addWidget(new QLabel(UiText::tr("Opacidade:"), this), 2, 0);
    opacity_ = new QSpinBox(this);
    opacity_->setRange(0, kPercent);
    opacity_->setSuffix(" %");
    opacity_->setKeyboardTracking(false);
    grid->addWidget(opacity_, 2, 1);
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);
    remove_ = new QPushButton(UiText::tr("Remover esta cor"), this);
    layout->addWidget(remove_);

    auto* description = new QLabel(
        UiText::tr("Arraste no canvas para pintar. Com todas as cores opacas, o degradê troca o que havia na área; "
        "com alguma translúcida, entra por cima da pintura."), this);
    description->setWordWrap(true);
    LiveTheme::Style(*description, []() { return ThemeProject::ToolPanelTheme::MoveDescriptionStyle(); });
    layout->addWidget(description);

    connect(type_, &QComboBox::activated, this, [this]() {
        library_.type = static_cast<GradientType>(type_->currentData().toInt());
        emit changed(library_);
    });
    connect(presets_, &QComboBox::activated, this, &GradientEditor::ChoosePreset);
    connect(save, &QPushButton::clicked, this, &GradientEditor::AskName);
    connect(delete_, &QPushButton::clicked, this, &GradientEditor::DeleteActivePreset);
    connect(bar_, &GradientBar::selectionChanged, this, &GradientEditor::SyncStop);
    connect(bar_, &GradientBar::stopsChanged, this, [this]() { AdoptActive(bar_->Gradient(), bar_->Selected()); });
    connect(bar_, &GradientBar::colorRequested, this, &GradientEditor::AskColor);
    connect(color_, &QPushButton::clicked, this, &GradientEditor::AskColor);
    connect(remove_, &QPushButton::clicked, this, &GradientEditor::RemoveSelectedStop);
    connect(source_, &QComboBox::activated, this, [this]() {
        const auto wanted = static_cast<GradientColorSource>(source_->currentData().toInt());
        ChangeSelectedStop([&](GradientStop& stop) {
            if (wanted == GradientColorSource::Fixed && stop.source != wanted) {   // começa pela cor que tinha
                const Color32 shown = stop.source == GradientColorSource::Primary ? primary_ : secondary_;
                stop.color = Color32(shown.r, shown.g, shown.b);
            }
            stop.source = wanted;
        });
    });
    connect(position_, &QDoubleSpinBox::valueChanged, this, [this](double percent) {
        bar_->MoveSelected(static_cast<int>(std::lround(percent * kPositionPerPercent)));
    });
    connect(opacity_, &QSpinBox::valueChanged, this, [this](int percent) {
        ChangeSelectedStop([&](GradientStop& stop) {
            stop.opacity = static_cast<uint8_t>(std::lround(static_cast<double>(percent) * kGradientOpaque / kPercent));
        });
    });
    SetLibrary(library_);
}

template <typename Change>
void GradientEditor::ChangeSelectedStop(Change change) {
    GradientPreset gradient = library_.active;
    change(gradient.stops[static_cast<size_t>(bar_->Selected())]);
    AdoptActive(gradient, bar_->Selected());
}

void GradientEditor::AdoptActive(const GradientPreset& gradient, int selected) {
    library_.active = gradient;
    bar_->SetGradient(gradient, selected);
    SyncPresets();
    SyncStop();
    emit changed(library_);
}

void GradientEditor::SetLibrary(const GradientLibrary& library) {
    library_ = library;
    type_->setCurrentIndex(type_->findData(static_cast<int>(library_.type)));   // `activated` só sai de clique
    bar_->SetGradient(library_.active, 0);
    SyncPresets();
    SyncStop();
}

void GradientEditor::SetColors(Color32 primary, Color32 secondary) {
    if (primary == primary_ && secondary == secondary_) {
        return;
    }
    primary_ = primary;
    secondary_ = secondary;
    bar_->SetColors(primary, secondary);
    if (isVisible()) {   // escondido, showEvent põe em dia
        SyncPresets();
        SyncStop();
    }
}

void GradientEditor::showEvent(QShowEvent* event) {
    SyncPresets();
    SyncStop();
    QWidget::showEvent(event);
}

int GradientEditor::ActivePresetOfUser() const { return IndexOf(library_.presets, library_.active); }

// Ordem da lista: "Personalizado" (só quando o degradê em uso não é nenhum dos outros), fábrica, pessoa.
void GradientEditor::SyncPresets() {
    const QSignalBlocker blocker(presets_);
    presets_->clear();
    const auto add = [this](const QString& name, const GradientPreset& preset) {
        QPixmap swatch(kSwatchSize);
        QPainter painter(&swatch);
        PaintGradientRamp(painter, swatch.rect(), ResolveGradient(preset, primary_, secondary_));
        painter.end();
        presets_->addItem(QIcon(swatch), name);
    };
    const auto& factory = FactoryGradients();
    const int in_factory = IndexOf(factory, library_.active);
    const int in_user = ActivePresetOfUser();
    const bool custom = in_factory < 0 && in_user < 0;
    if (custom) {
        add(UiText::tr("Personalizado"), library_.active);
    }
    for (const GradientPreset& preset : factory) {
        add(UiText::FromEngine(preset.name), preset);
    }
    for (const GradientPreset& preset : library_.presets) {
        add(QString::fromStdString(preset.name), preset);
    }
    presets_->setCurrentIndex(custom ? 0 : in_factory >= 0 ? in_factory : static_cast<int>(factory.size()) + in_user);
    delete_->setEnabled(in_user >= 0);
}

void GradientEditor::SyncStop() {
    const QSignalBlocker block_source(source_);
    const QSignalBlocker block_position(position_);
    const QSignalBlocker block_opacity(opacity_);
    const auto at = static_cast<size_t>(bar_->Selected());
    const GradientStop& stop = library_.active.stops[at];
    const Color32 color = ResolveGradient(library_.active, primary_, secondary_)[at].color;
    source_->setCurrentIndex(source_->findData(static_cast<int>(stop.source)));
    QPixmap swatch(kColorIconSize);
    swatch.fill(QColor(color.r, color.g, color.b));
    color_->setIcon(QIcon(swatch));
    position_->setValue(stop.position / kPositionPerPercent);
    opacity_->setValue(static_cast<int>(std::lround(static_cast<double>(stop.opacity) * kPercent / kGradientOpaque)));
    remove_->setEnabled(library_.active.stops.size() > kMinGradientStops);
}

void GradientEditor::ChoosePreset(int index) {
    const auto& factory = FactoryGradients();
    const bool custom = presets_->count() > static_cast<int>(factory.size() + library_.presets.size());
    index -= custom ? 1 : 0;
    if (index < 0) {
        return;   // "Personalizado" é o que já está em uso
    }
    const auto at = static_cast<size_t>(index);
    AdoptActive(at < factory.size() ? factory[at] : library_.presets[at - factory.size()], 0);
}

void GradientEditor::AskName() {
    bool accepted = false;
    const int mine = ActivePresetOfUser();
    const QString suggested = mine >= 0 || IndexOfName(library_.presets, library_.active.name) >= 0
                                  ? QString::fromStdString(library_.active.name) : UiText::tr("Meu degradê");
    const QString name = QInputDialog::getText(this, UiText::tr("Salvar Degradê"), UiText::tr("Nome:"), QLineEdit::Normal, suggested, &accepted);
    const std::string fits = NameThatFits(name);
    if (!accepted || fits.empty()) {
        return;
    }
    if (IndexOfName(library_.presets, fits) >= 0 &&
        QMessageBox::question(this, UiText::tr("Salvar Degradê"),
                              UiText::tr("Já existe um degradê \"%1\". Trocar pelo que está em uso?")
                                  .arg(QString::fromStdString(fits))) != QMessageBox::Yes) {
        return;
    }
    if (!SaveAs(name)) {
        QMessageBox::warning(this, UiText::tr("Salvar Degradê"),
                             IndexOfName(FactoryGradients(), fits) >= 0
                                 ? UiText::tr("Esse nome é de um degradê de fábrica. Escolha outro.")
                                 : UiText::tr("A lista aceita até %1 degradês. Apague algum antes.").arg(kMaxGradientPresets));
    }
}

bool GradientEditor::SaveAs(const QString& name) {
    GradientPreset preset = library_.active;
    preset.name = NameThatFits(name);
    if (preset.name.empty() || IndexOfName(FactoryGradients(), preset.name) >= 0) {
        return false;
    }
    const int existing = IndexOfName(library_.presets, preset.name);
    if (existing >= 0) {
        library_.presets[static_cast<size_t>(existing)] = preset;
    } else if (library_.presets.size() < kMaxGradientPresets) {
        library_.presets.push_back(preset);
    } else {
        return false;
    }
    AdoptActive(preset, bar_->Selected());
    return true;
}

void GradientEditor::DeleteActivePreset() {
    const int mine = ActivePresetOfUser();
    if (mine < 0) {
        return;
    }
    library_.presets.erase(library_.presets.begin() + mine);
    AdoptActive(library_.active, bar_->Selected());
}

int GradientEditor::AddPresets(const std::vector<GradientPreset>& presets) {
    const int added = AddGradientPresets(library_, presets);
    if (added > 0) {
        AdoptActive(library_.active, bar_->Selected());
    }
    return added;
}

void GradientEditor::RemoveSelectedStop() {
    if (library_.active.stops.size() <= kMinGradientStops) {
        return;
    }
    GradientPreset gradient = library_.active;
    gradient.stops.erase(gradient.stops.begin() + bar_->Selected());
    AdoptActive(gradient, std::max(0, bar_->Selected() - 1));
}

void GradientEditor::SetSelectedColor(Color32 color) {
    ChangeSelectedStop([&](GradientStop& stop) {
        stop.source = GradientColorSource::Fixed;
        stop.color = Color32(color.r, color.g, color.b);
    });
}

void GradientEditor::AskColor() {
    const Color32 now =
        ResolveGradient(library_.active, primary_, secondary_)[static_cast<size_t>(bar_->Selected())].color;
    const QColor chosen = QColorDialog::getColor(QColor(now.r, now.g, now.b), this, UiText::tr("Cor do Degradê"));
    if (chosen.isValid()) {
        SetSelectedColor(Color32(static_cast<uint8_t>(chosen.red()), static_cast<uint8_t>(chosen.green()),
                                 static_cast<uint8_t>(chosen.blue())));
    }
}

} // namespace Draw
