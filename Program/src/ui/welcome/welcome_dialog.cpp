#include "welcome_dialog.hpp"
#include "ui_welcome_dialog.h"

#include "../common/app_language.hpp"
#include "../common/ui_text.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_thumbnail.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/welcome_theme.hpp"
#include "../theme/theme.hpp"
#include "../theme/theme_storage.hpp"
#include "choice_cards.hpp"
#include "floating_picture.hpp"
#include <QEvent>
#include <QLabel>
#include <QStyle>

namespace Draw {

namespace {

constexpr char kIconPath[] = ":/icons/draw.png";
constexpr char kSumiPath[] = ":/mascot/sumi-chibi.png";
constexpr int kBigIconPx = 150;
constexpr int kSmallIconPx = 60;
constexpr int kSumiPx = 270;

constexpr QSize kLanguageCard(190, 24);
constexpr QSize kThemeCard(270, 152);
constexpr QSize kInterfaceCard(168, 94);
constexpr int kInterfaceColumns = 3;

constexpr char kPortugueseKey[] = "pt";
constexpr char kEnglishKey[] = "en";
constexpr char kDarkKey[] = "escuro";
constexpr char kLightKey[] = "claro";
constexpr char kPanelsKey[] = "paineis";
constexpr char kMineKey[] = "meu";
constexpr char kClassicKey[] = "classico";   // a figura dos painéis de sempre e o começo de quem monta o seu
constexpr char kDotProperty[] = "current";

QIcon InterfacePicture(const QString& factory_key, const ThemeSpec& theme, const QSize& size) {
    const QPixmap picture = Zones::InterfaceThumbnail(*Zones::FindFactory(factory_key), theme, size);
    return QIcon(picture);
}

ThemeSpec ThemeOf(const QString& key) {
    return key == QLatin1String(kLightKey) ? ThemePresets::DrawLight() : ThemePresets::DrawDark();
}

QString KeyOfActiveTheme() {
    for (const char* key : {kDarkKey, kLightKey}) {
        if (SameTheme(ThemeOf(QLatin1String(key)), Theme::Active())) {
            return QLatin1String(key);
        }
    }
    return {};
}

} // namespace

WelcomeDialog::WelcomeDialog(const WelcomeChoices& current, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::WelcomeDialog>()), own_interface_(current.interface) {
    ui_->setupUi(this);
    LiveTheme::Style(*this, []() { return ThemeProject::WelcomeTheme::DialogStyle(); });
    BuildCards();
    ConnectButtons();
    FillTexts();
    languages_->Select(QLatin1String(ResolveUiLanguage(current.language) == UiLanguage::English ? kEnglishKey : kPortugueseKey));
    interfaces_->Select(current.interface.isEmpty() ? QString::fromLatin1(kPanelsKey) : current.interface);
    ShowInterfaceDetails();
    LiveTheme::OnChange(*this, [this]() {
        FillInterfaceCards();
        themes_->Select(KeyOfActiveTheme());
    });
    ShowStep();
}

WelcomeDialog::~WelcomeDialog() = default;

void WelcomeDialog::BuildCards() {
    languages_ = new ChoiceCards(2, kLanguageCard, ui_->languagePage);
    ui_->languageLayout->addWidget(languages_);
    themes_ = new ChoiceCards(2, kThemeCard, ui_->themePage);
    ui_->themeLayout->addWidget(themes_);
    interfaces_ = new ChoiceCards(kInterfaceColumns, kInterfaceCard, ui_->interfacePage);
    ui_->interfaceLayout->insertWidget(0, interfaces_);
}

void WelcomeDialog::ConnectButtons() {
    connect(languages_, &ChoiceCards::picked, this, [this]() { InstallUiLanguage(Choices().language); });
    connect(themes_, &ChoiceCards::picked, this, [this](const QString& key) { PreviewTheme(ThemeOf(key)); });
    connect(interfaces_, &ChoiceCards::picked, this, &WelcomeDialog::ShowInterfaceDetails);
    connect(ui_->skip, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui_->back, &QPushButton::clicked, this, [this]() { GoTo(static_cast<Step>(ui_->steps->currentIndex() - 1)); });
    connect(ui_->next, &QPushButton::clicked, this, [this]() { GoTo(static_cast<Step>(ui_->steps->currentIndex() + 1)); });
    connect(ui_->start, &QPushButton::clicked, this, &QDialog::accept);
}

WelcomeChoices WelcomeDialog::Choices() const {
    WelcomeChoices choices;
    choices.language = languages_->Selected() == QLatin1String(kEnglishKey) ? UiLanguage::English
                                                                          : UiLanguage::PortugueseBrazil;
    const QString key = interfaces_->Selected();
    if (key.isEmpty()) {
        choices.interface = own_interface_;
    } else if (key == QLatin1String(kMineKey)) {
        choices.interface = QLatin1String(kClassicKey);
    } else if (key != QLatin1String(kPanelsKey)) {
        choices.interface = key;
    }
    return choices;
}

void WelcomeDialog::PreviewTheme(const ThemeSpec& spec) {
    theme_.Preview(spec);
}

bool WelcomeDialog::SaveTheme(QString* error) {
    return theme_.Commit(ThemeStorage::DefaultFilePath(), error);
}

WelcomeDialog::Step WelcomeDialog::CurrentStep() const {
    return static_cast<Step>(ui_->steps->currentIndex());
}

void WelcomeDialog::GoTo(Step step) {
    ui_->steps->setCurrentIndex(static_cast<int>(step));
    ShowStep();
}

// O idioma trocou: tudo o que já está escrito na tela é refeito.
void WelcomeDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        ui_->retranslateUi(this);
        FillTexts();
        ShowHeader(CurrentStep());
    }
}

void WelcomeDialog::FillTexts() {
    // Cada língua no próprio nome: quem não lê a atual acha a sua.
    languages_->SetCard(QLatin1String(kPortugueseKey), QStringLiteral("Português (Brasil)"));
    languages_->SetCard(QLatin1String(kEnglishKey), QStringLiteral("English"));
    FillThemeCards();
    FillInterfaceCards();
}

void WelcomeDialog::FillThemeCards() {
    const QString look = QLatin1String(kClassicKey);
    themes_->SetCard(QLatin1String(kDarkKey), UiText::tr("Escuro"), InterfacePicture(look, ThemePresets::DrawDark(), kThemeCard));
    themes_->SetCard(QLatin1String(kLightKey), UiText::tr("Claro"), InterfacePicture(look, ThemePresets::DrawLight(), kThemeCard));
    themes_->Select(KeyOfActiveTheme());
}

void WelcomeDialog::FillInterfaceCards() {
    const QString classic = QLatin1String(kClassicKey);
    const auto picture = [](const QString& key) { return InterfacePicture(key, Theme::Active(), kInterfaceCard); };
    for (const Zones::InterfaceSpec& factory : Zones::FactoryInterfaces()) {
        interfaces_->SetCard(factory.factory_key, Zones::ShownName(factory), picture(factory.factory_key));
    }
    interfaces_->SetCard(QLatin1String(kPanelsKey), UiText::tr("Painéis"), picture(classic));
    interfaces_->SetCard(QLatin1String(kMineKey), UiText::tr("Montar a minha"), picture(classic));
    ShowInterfaceDetails();
}

void WelcomeDialog::ShowInterfaceDetails() {
    const QString key = interfaces_->Selected();
    QString details;
    if (key == QLatin1String(kPanelsKey)) {
        details = UiText::tr("Janelas que você solta, empilha e muda de lugar.");
    } else if (key == QLatin1String(kMineKey)) {
        details = UiText::tr("Abre o Clássico para você arrumar: puxe um painel pelo nome para mudar de lugar, "
                             "juntar em abas ou soltar. O DRAW guarda o seu arranjo.");
    } else if (const Zones::InterfaceSpec* factory = Zones::FindFactory(key)) {
        details = Zones::DetailsOf(*factory);
    } else {
        details = UiText::tr("Fica a interface que você criou.");
    }
    ui_->interfaceDetails->setText(details);
}

void WelcomeDialog::ShowStep() {
    const int current = ui_->steps->currentIndex();
    // Só a página à vista conta para o tamanho: a das interfaces é bem mais alta que as outras.
    for (int page = 0; page < ui_->steps->count(); ++page) {
        const QSizePolicy::Policy policy = page == current ? QSizePolicy::Preferred : QSizePolicy::Ignored;
        ui_->steps->widget(page)->setSizePolicy(QSizePolicy::Preferred, policy);
    }
    ui_->steps->adjustSize();

    const bool last = CurrentStep() == Step::Start;
    ui_->back->setVisible(current > 0);
    ui_->skip->setVisible(!last);
    ui_->next->setVisible(!last);
    QPushButton* main_button = last ? ui_->start : ui_->next;
    main_button->setDefault(true);
    main_button->setFocus();
    ShowHeader(CurrentStep());
    MarkDots(current);
}

void WelcomeDialog::ShowHeader(Step step) {
    switch (step) {
    case Step::Language:
        ui_->picture->Show(QLatin1String(kIconPath), kBigIconPx);
        ui_->title->setText(UiText::tr("Boas-vindas ao DRAW"));
        ui_->subtitle->setText(UiText::tr("Em que idioma você quer usar?"));
        break;
    case Step::Theme:
        ui_->picture->Show(QLatin1String(kIconPath), kSmallIconPx);
        ui_->title->setText(UiText::tr("Claro ou escuro?"));
        ui_->subtitle->setText(UiText::tr("Clique para ver como fica."));
        break;
    case Step::Interface:
        ui_->picture->Show(QLatin1String(kIconPath), kSmallIconPx);
        ui_->title->setText(UiText::tr("Como você gosta de trabalhar?"));
        ui_->subtitle->setText(UiText::tr("Em todas dá para mudar os painéis de lugar depois."));
        break;
    case Step::Start:
        ui_->picture->Show(QLatin1String(kSumiPath), kSumiPx);
        ui_->title->setText(UiText::tr("Vamos desenhar, então!"));
        ui_->subtitle->setText(UiText::tr("Para mudar de ideia: Editar → Preferências."));
        break;
    }
}

void WelcomeDialog::MarkDots(int step) {
    const QList<QLabel*> dots{ui_->dot1, ui_->dot2, ui_->dot3, ui_->dot4};
    for (int i = 0; i < dots.size(); ++i) {
        dots[i]->setProperty(kDotProperty, i == step);
        dots[i]->style()->unpolish(dots[i]);   // a folha de estilos só relê a propriedade assim
        dots[i]->style()->polish(dots[i]);
    }
}

} // namespace Draw
