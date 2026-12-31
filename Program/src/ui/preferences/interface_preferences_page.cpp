#include "interface_preferences_page.hpp"
#include "../theme/live_theme.hpp"
#include "ui_interface_preferences_page.h"

#include "../common/ui_text.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_colors.hpp"
#include "../interface/interface_file.hpp"
#include "../interface/interface_thumbnail.hpp"
#include "../interface/theme_shades.hpp"
#include <QDesktopServices>
#include <QUrl>

namespace Draw {

namespace {

constexpr int kRequestRole = Qt::UserRole;
constexpr int kDetailsRole = Qt::UserRole + 1;
constexpr char kPanelsLookLike[] = "classico";

} // namespace

InterfacePreferencesPage::InterfacePreferencesPage(const QString& chosen, bool zones_on, QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::InterfacePreferencesPage>()), chosen_(chosen), zones_on_(zones_on) {
    ui_->setupUi(this);
    own_theme_ = Zones::OwnTheme();
    used_colors_ = Zones::UsesInterfaceColors();
    ui_->useColors->setChecked(used_colors_);
    Fill();
    LiveTheme::OnChange(*this, [this]() { Refill(); });   // as miniaturas usam as cores do tema
    connect(ui_->useColors, &QCheckBox::toggled, this, [this]() {
        Refill();
        ShowDetails();
        emit colorsChanged();
    });
    connect(ui_->interfaces, &QListWidget::currentItemChanged, this, [this]() {
        if (UsesColors()) {
            emit colorsChanged();
        }
    });
    connect(ui_->interfaces, &QListWidget::currentItemChanged, this, &InterfacePreferencesPage::ShowDetails);
    connect(ui_->openFolder, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(Zones::InterfacesFolder()));
    });
    connect(ui_->openCreator, &QPushButton::clicked, this, [this]() { emit creatorRequested(Selected()); });
    Select(chosen_);
    chosen_ = Selected();   // a gravada pode ter sido apagada: aí a página abre nos painéis
    ShowDetails();
}

InterfacePreferencesPage::~InterfacePreferencesPage() = default;

void InterfacePreferencesPage::Refill() {
    if (!UsesColors()) {
        own_theme_ = Zones::OwnTheme();   // a aba Tema pode estar mostrando outro
    }
    const QString selected = Selected();
    const QSignalBlocker quiet(ui_->interfaces);
    ui_->interfaces->clear();
    Fill();
    Select(selected);
}

bool InterfacePreferencesPage::UsesColors() const {
    return ui_->useColors->isChecked();
}

void InterfacePreferencesPage::SetUsesColors(bool on) {
    ui_->useColors->setChecked(on);
}

void InterfacePreferencesPage::Fill() {
    AddChoice(*Zones::FindFactory(QLatin1String(kPanelsLookLike)), UiText::tr("Painéis (atual)"), QString());
    ui_->interfaces->item(0)->setData(kDetailsRole, UiText::tr("O DRAW de sempre: painéis que você solta, empilha e muda de lugar."));
    for (const Zones::InterfaceSpec& factory : Zones::FactoryInterfaces()) {
        AddChoice(factory, Zones::ShownName(factory), Zones::RequestFor(factory));
    }
    for (const Zones::InterfaceSpec& saved : Zones::LoadSaved()) {
        AddChoice(saved, saved.name, Zones::RequestFor(saved));
    }
}

void InterfacePreferencesPage::AddChoice(const Zones::InterfaceSpec& spec, const QString& name, const QString& request) {
    QListWidget* list = ui_->interfaces;
    const ThemeSpec colors = UsesColors() && !request.isEmpty() ? Zones::BuildTheme(spec.theme) : own_theme_;
    const QPixmap picture = Zones::InterfaceThumbnail(spec, colors, list->iconSize());
    QIcon icon(picture);
    icon.addPixmap(picture, QIcon::Selected);   // sem o tom de seleção por cima: as cores são a informação
    auto* item = new QListWidgetItem(icon, name, list);
    item->setData(kRequestRole, request);
    item->setData(kDetailsRole, Zones::DetailsOf(spec));
    if (!Zones::HasMenu(spec)) {
        item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        item->setToolTip(UiText::tr("Sem o menu não haveria como voltar aqui. Ponha o menu nela pelo Criador."));
    }
}

void InterfacePreferencesPage::Select(const QString& request) {
    QListWidget* list = ui_->interfaces;
    list->setCurrentRow(0);
    for (int row = 0; row < list->count(); ++row) {
        if (list->item(row)->data(kRequestRole).toString() == request) {
            list->setCurrentRow(row);
        }
    }
}

QString InterfacePreferencesPage::Selected() const {
    const QListWidgetItem* item = ui_->interfaces->currentItem();
    return item ? item->data(kRequestRole).toString() : QString();
}

QListWidget* InterfacePreferencesPage::List() const noexcept {
    return ui_->interfaces;
}

void InterfacePreferencesPage::ShowDetails() {
    const QListWidgetItem* item = ui_->interfaces->currentItem();
    ui_->details->setText(item ? item->data(kDetailsRole).toString() : QString());
    ui_->useColors->setEnabled(!Selected().isEmpty());   // os painéis de sempre não têm cores próprias
    const bool needs_restart = zones_on_ && Selected().isEmpty();
    ui_->when->setText(needs_restart ? UiText::tr("Os painéis voltam quando você abrir o DRAW de novo, do jeito que estavam.")
                                     : UsesColors() ? UiText::tr("Vale ao confirmar com OK. O seu tema fica guardado.")
                                     : UiText::tr("Vale ao confirmar com OK. As cores continuam as do seu tema."));
}

} // namespace Draw
