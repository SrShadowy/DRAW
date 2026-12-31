// A tela de boas-vindas: quando ela aparece, os quatro passos, o idioma e as cores mudando na própria
// tela, e o que sobra ao terminar ou desistir.
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/common/app_language.hpp"
#include "../src/ui/theme/live_theme.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "../src/ui/welcome/first_opening.hpp"
#include "../src/ui/welcome/welcome_dialog.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>

using namespace Draw;

namespace {

using Step = WelcomeDialog::Step;
constexpr int kSettleMs = 350;   // a figura leva 280 ms para mudar de tamanho
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

// O tempo inteiro: PumpEventsFor volta assim que não há evento pendente, no meio da animação.
void Settle() {
    (void)DrawTest::WaitFor([]() { return false; }, kSettleMs);
}

QString Title(const WelcomeDialog& dialog) {
    return dialog.findChild<QLabel*>("title")->text();
}

void Press(WelcomeDialog& dialog, const char* name) {
    auto* button = dialog.findChild<QAbstractButton*>(name);
    Check(button && button->isVisible(), QString("%1 está à vista").arg(name));
    if (button) {
        button->click();
    }
    Settle();
}

void Shot(WelcomeDialog& dialog, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        dialog.grab().save(QDir(folder).filePath(QStringLiteral("boasvindas_%1.png").arg(name)));
    }
}

void TestWhenItAppears() {
    std::cout << "[1] Só aparece sem nada gravado" << std::endl;
    QTemporaryDir folder;
    Check(Welcome::IsFirstOpening(folder.path()), "pasta vazia é a primeira vez");
    Check(Welcome::IsFirstOpening(folder.filePath("nao_existe")), "pasta que nem existe também");
    for (const char* file : {"settings.bin", "workspaces.bin"}) {
        QTemporaryDir used;
        QFile saved(used.filePath(file));
        Check(saved.open(QIODevice::WriteOnly), "criar o arquivo");
        saved.close();
        Check(!Welcome::IsFirstOpening(used.path()), QString("com %1 já não é").arg(file));
    }
}

// Todo texto cabe, nenhum cartão passa da janela nem fica por cima de outro.
void CheckFits(WelcomeDialog& dialog, const QString& where) {
    for (const QWidget* child : dialog.findChildren<QWidget*>()) {
        const bool matters = qobject_cast<const QLabel*>(child) || qobject_cast<const QAbstractButton*>(child);
        if (!matters || !child->isVisible()) {
            continue;
        }
        const QRect area(child->mapTo(&dialog, QPoint(0, 0)), child->size());
        Check(dialog.rect().contains(area), QString("%1: %2 passa da janela").arg(where, child->objectName()));
        Check((child->visibleRegion().boundingRect().size() == child->size()), QString("%1: %2 cortado pela beirada").arg(where, child->objectName()));
        for (const QToolButton* card : dialog.findChildren<QToolButton*>()) {
            const QRect other(card->mapTo(&dialog, QPoint(0, 0)), card->size());
            Check(card == child || !card->isVisible() || !other.intersects(area),
                  QString("%1: %2 por cima de %3").arg(where, child->objectName(), card->objectName()));
        }
        const auto* label = qobject_cast<const QLabel*>(child);
        if (label && !label->text().isEmpty()) {
            Check(label->height() >= label->heightForWidth(label->width()), QString("%1: %2 cortado").arg(where, label->objectName()));
        }
    }
}

void TestWalk(UiLanguage language, const ThemeSpec& theme, const QString& name) {
    std::cout << "[2] Os quatro passos: " << name.toStdString() << std::endl;
    Theme::SetActive(theme);
    InstallUiLanguage(language);
    WelcomeDialog dialog({language, QString()});
    dialog.show();
    Settle();
    const QSize size = dialog.size();
    for (int step = 0; step < 4; ++step) {
        Check(dialog.CurrentStep() == static_cast<Step>(step), "na ordem");
        Shot(dialog, name + QString::number(step + 1));
        CheckFits(dialog, name + QString::number(step + 1));
        Check(dialog.size() == size, "a janela não muda de tamanho");
        if (step < 3) {
            Press(dialog, "next");
        }
    }
    Press(dialog, "back");
    Check(dialog.CurrentStep() == Step::Interface, "voltar");
    Press(dialog, "next");
    Press(dialog, "start");
    Check(dialog.result() == QDialog::Accepted && !dialog.isVisible(), "Começar termina");
    Check(dialog.Choices().language == language && dialog.Choices().interface.isEmpty(), "sem mexer, fica o de sempre");
}

void TestChoosing() {
    std::cout << "[3] Idioma e tema na hora; interface e desistir" << std::endl;
    InstallUiLanguage(UiLanguage::PortugueseBrazil);
    Theme::SetActive(ThemePresets::SoftGraphite());
    {
        WelcomeDialog dialog({UiLanguage::PortugueseBrazil, QString()});
        dialog.show();
        const QString portuguese = Title(dialog);
        Press(dialog, "en");
        Check(Title(dialog) != portuguese, "o título troca de idioma na hora");
        Check(dialog.Choices().language == UiLanguage::English, "inglês escolhido");
        Press(dialog, "pt");
        Check(Title(dialog) == portuguese, "e volta");
        Press(dialog, "next");
        Press(dialog, "claro");
        Check(LiveTheme::IsLight(), "o tema claro vale na hora");
        Press(dialog, "next");
        Press(dialog, "essencial");
        Check(dialog.Choices().interface == "essencial", "a interface escolhida");
        Press(dialog, "meu");
        Check(dialog.Choices().interface == "classico", "montar a minha começa do Clássico");
        Press(dialog, "paineis");
        Check(dialog.Choices().interface.isEmpty(), "os painéis de sempre");
        dialog.reject();
    }
    Check(SameTheme(Theme::Active(), ThemePresets::SoftGraphite()), "desistir devolve o tema");
}

void TestClassicFirst() {
    std::cout << "[5] Quem abre pela primeira vez: a pergunta aparece com a Clássico marcada" << std::endl;
    Theme::SetActive(ThemePresets::DrawDark());
    WelcomeDialog skipped(Welcome::FirstChoices());
    Check(skipped.Choices().interface == "classico", "pular fica com a Clássico");
    WelcomeDialog dialog(Welcome::FirstChoices());
    dialog.show();
    Press(dialog, "next");
    Press(dialog, "next");
    Shot(dialog, "primeira_vez");
    Press(dialog, "paineis");
    Check(dialog.Choices().interface.isEmpty(), "e os painéis de sempre continuam à escolha");
}

void TestKeepsWhatIsMine() {
    std::cout << "[4] A interface e o tema do usuário não se perdem ao rever" << std::endl;
    ThemeSpec mine = ThemePresets::DrawDark();
    mine.colors.brand.primary = QStringLiteral("#AA5500");
    Theme::SetActive(mine);
    WelcomeDialog dialog({UiLanguage::PortugueseBrazil, QStringLiteral("/pasta/Minha.interface")});
    dialog.show();
    Press(dialog, "next");
    Press(dialog, "next");
    Press(dialog, "next");
    Press(dialog, "start");
    Check(dialog.Choices().interface == "/pasta/Minha.interface", "a interface criada continua");
    Check(SameTheme(Theme::Active(), mine), "o tema próprio continua");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    InstallAppAppearance();
    TestWhenItAppears();
    TestWalk(UiLanguage::PortugueseBrazil, ThemePresets::DrawDark(), "pt_escuro");
    TestWalk(UiLanguage::English, ThemePresets::DrawLight(), "en_claro");
    TestChoosing();
    TestKeepsWhatIsMine();
    TestClassicFirst();
    if (g_failures > 0) {
        std::cerr << "WelcomeUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "WelcomeUi: todos os testes passaram." << std::endl;
    return 0;
}
