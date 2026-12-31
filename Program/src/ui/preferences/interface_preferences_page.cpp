#include "interface_preferences_page.hpp"
#include "../theme/live_theme.hpp"
#include "ui_interface_preferences_page.h"

#include "../common/ui_text.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_file.hpp"
#include "../interface/interface_thumbnail.hpp"
#include "../theme/theme.hpp"
#include <QDesktopServices>
#include <QUrl>

namespace Draw {

namespace {

constexpr int kRequestRole = Qt::UserRole;
constexpr int kDetailsRole = Qt::UserRole + 1;
constexpr char kPanelsLookLike[] = "classico";

QString DetailsOf(const Zones::InterfaceSpec& spec) {
    if (spec.factory_key == "classico") {
        return UiText::tr("Tudo à vista, com os painéis dos dois lados.");
    }
    if (spec.factory_key == "estudio") {
        return UiText::tr("Mais controle: colunas completas que se recolhem e voltam quando a caneta chega perto.");
    }
    if (spec.factory_key == "essencial") {
        return UiText::tr("O desenho em primeiro lugar: ferramentas, cor e camadas; o resto abre num toque.");
    }
    if (spec.factory_key == "imersivo") {
        return UiText::tr("Só o desenho. Tudo fica escondido nas bordas e aparece quando a caneta chega perto.");
    }
    return UiText::tr("Criada por você.");
}

} // namespace

InterfacePreferencesPage::InterfacePreferencesPage(const QString& chosen, bool zones_on, QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::InterfacePreferencesPage>()), chosen_(chosen), zones_on_(zones_on) {
    ui_->setupUi(this);
    Fill();
    LiveTheme::OnChange(*this, [this]() {   // as miniaturas usam as cores do tema
        const QString selected = Selected();
        const QSignalBlocker quiet(ui_->interfaces);
        ui_->interfaces->clear();
        Fill();
        Select(selected);
    });
    connect(ui_->interfaces, &QListWidget::currentItemChanged, this, &InterfacePreferencesPage::ShowDetails);
    connect(ui_->openFolder, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(Zones::InterfacesFolder()));
    });
    Select(chosen_);
    chosen_ = Selected();   // a gravada pode ter sido apagada: aí a página abre nos painéis
    ShowDetails();
}

InterfacePreferencesPage::~InterfacePreferencesPage() = default;

void InterfacePreferencesPage::Fill() {
    AddChoice(*Zones::FindFactory(QLatin1String(kPanelsLookLike)), UiText::tr("Painéis (atual)"), QString());
    ui_->interfaces->item(0)->setData(kDetailsRole, UiText::tr("O DRAW de sempre: painéis que você solta, empilha e muda de lugar."));
    for (const Zones::InterfaceSpec& factory : Zones::FactoryInterfaces()) {
        AddChoice(factory, factory.name, Zones::RequestFor(factory));
    }
    for (const Zones::InterfaceSpec& saved : Zones::LoadSaved()) {
        AddChoice(saved, saved.name, Zones::RequestFor(saved));
    }
}

void InterfacePreferencesPage::AddChoice(const Zones::InterfaceSpec& spec, const QString& name, const QString& request) {
    QListWidget* list = ui_->interfaces;
    const QPixmap picture = Zones::InterfaceThumbnail(spec, Theme::Active(), list->iconSize());
    QIcon icon(picture);
    icon.addPixmap(picture, QIcon::Selected);   // sem o tom de seleção por cima: as cores são a informação
    auto* item = new QListWidgetItem(icon, name, list);
    item->setData(kRequestRole, request);
    item->setData(kDetailsRole, DetailsOf(spec));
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
    const bool needs_restart = zones_on_ && Selected().isEmpty();
    ui_->when->setText(needs_restart ? UiText::tr("Os painéis voltam quando você abrir o DRAW de novo, do jeito que estavam.")
                                     : UiText::tr("Vale ao confirmar com OK. As cores continuam as do seu tema."));
}

} // namespace Draw
