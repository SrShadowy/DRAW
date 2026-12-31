#include "interface_startup.hpp"

#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"
#include "../creator/creator_link.hpp"
#include "../main_window/startmain.h"
#include "interface_choice.hpp"
#include "interface_colors.hpp"
#include "interface_file.hpp"
#include "live_shell.hpp"
#include "theme_switch.hpp"
#include <QMenu>
#include <QStatusBar>
#include <QTimer>
#include <QWidget>

namespace Draw::Zones {

namespace {

constexpr int kMessageMs = 6000;

std::optional<InterfaceSpec> FindRequested(const QString& requested) {
    QString error;
    std::optional<InterfaceSpec> spec = FindInterface(requested, &error);
    if (!spec) {
        LOG_WARN("Interface", "'{}' não é uma interface de fábrica (classico, estudio, essencial, imersivo) nem "
                              "um arquivo que dê para usar: {}. Abrindo como sempre.",
                 requested.toStdString(), error.toStdString());
    }
    return spec;
}

void Remember(const QString& request) {
    QString error;
    if (!RememberInterface(request, &error)) {
        LOG_WARN("Interface", "A escolha vale só até fechar o DRAW. {}", error.toStdString());
    }
}

// O arquivo da interface em uso; chave de fábrica quando ainda é uma delas.
constexpr char kSourceProperty[] = "interfaceSource";

// Quem mexe numa de fábrica ganha uma cópia, como no Criador: a original fica para recomeçar.
void KeepArrangement(StartMain& window, LiveShell& shell) {
    InterfaceSpec spec = shell.Spec();
    const bool copy = spec.IsFactory();
    QString path = shell.property(kSourceProperty).toString();
    if (copy) {
        spec.based_on = spec.name;
        spec.name = FreeCopyName(spec.name);
        spec.factory_key.clear();
        path = PathFor(spec.name);
    }
    QString error;
    if (!SaveInterface(path, spec, &error)) {
        LOG_WARN("Interface", "O arranjo vale só até fechar o DRAW. {}", error.toStdString());
        window.statusBar()->showMessage(error, kMessageMs);
        return;
    }
    if (copy) {
        shell.AdoptIdentity(spec);
        shell.setProperty(kSourceProperty, path);
        Remember(path);
        window.statusBar()->showMessage(
            UiText::tr("Seu arranjo ficou guardado em \"%1\". A interface de fábrica continua igual.").arg(spec.name),
            kMessageMs);
    }
}

void Use(LiveShell& shell, const InterfaceSpec& choice) {
    ApplyColorsOf(choice);
    shell.SetSpec(choice);
    shell.setProperty(kSourceProperty, RequestFor(choice));
    Remember(RequestFor(choice));
}

// As de fábrica, as que o usuário salvou e a entrada do Criador.
void OfferInterfaces(StartMain& window, LiveShell& shell, QWidget& anchor) {
    QMenu menu(&anchor);
    std::vector<InterfaceSpec> choices = FactoryInterfaces();
    for (InterfaceSpec& saved : LoadSaved()) {
        choices.push_back(std::move(saved));
    }
    for (const InterfaceSpec& choice : choices) {
        QAction* action = menu.addAction(ShownName(choice));
        action->setCheckable(true);
        action->setChecked(choice.name == shell.Spec().name);
        action->setEnabled(HasMenu(choice));
        // Na volta do laço de eventos: o botão clicado é uma das peças que a troca desmonta.
        QObject::connect(action, &QAction::triggered, &shell, [&shell, choice]() { Use(shell, choice); }, Qt::QueuedConnection);
    }
    menu.addSeparator();
    QObject::connect(menu.addAction(UiText::tr("Criar ou editar…")), &QAction::triggered, &shell,
                     [&window]() { Creator::CreatorHost::Open(window, InstalledRequest(window)); }, Qt::QueuedConnection);
    menu.exec(anchor.mapToGlobal(QPoint(0, anchor.height())));
}

} // namespace

QString RequestedInterface() {
    const QString asked = qEnvironmentVariable(kInterfaceEnvVar).trimmed();
    if (asked == QLatin1String(kDockPanelsRequest)) {
        return {};
    }
    return asked.isEmpty() ? ChosenInterface() : asked;
}

LiveShell* InstalledShell(const StartMain& window) {
    return qobject_cast<LiveShell*>(window.centralWidget());
}

QString InstalledRequest(const StartMain& window) {
    const LiveShell* shell = InstalledShell(window);
    return shell ? shell->property(kSourceProperty).toString() : QString();
}

bool ReturnToClassic(StartMain& window) {
    if (InstalledRequest(window).isEmpty()) {
        return false;
    }
    // Na volta do laço de eventos: a tecla pode ter chegado por uma peça que a troca desmonta.
    QTimer::singleShot(0, InstalledShell(window), [&window]() {
        Use(*InstalledShell(window), *FindFactory(QStringLiteral("classico")));
        window.statusBar()->showMessage(UiText::tr("De volta ao Clássico."), kMessageMs);
    });
    return true;
}

LiveShell* InstallInterface(StartMain& window, const QString& requested) {
    if (requested.isEmpty()) {
        return nullptr;
    }
    const std::optional<InterfaceSpec> spec = FindRequested(requested);
    if (!spec) {
        return nullptr;
    }
    if (!HasMenu(*spec)) {
        // Editada fora daqui (Criador, arquivo trocado): montá-la deixaria a pessoa sem como voltar.
        LOG_WARN("Interface", "'{}' está sem menu e não foi montada.", requested.toStdString());
        window.statusBar()->showMessage(
            UiText::tr("\"%1\" está sem o menu e não pode ser usada. Ponha o menu nela pelo Criador.").arg(spec->name), kMessageMs);
        return nullptr;
    }
    LiveShell* shell = InstalledShell(window);
    if (!shell) {
        shell = LiveShell::Install(window);
        QObject::connect(shell, &LiveShell::interfacePickRequested, shell,
                         [&window, shell](QWidget* anchor) { OfferInterfaces(window, *shell, *anchor); });
        // Na volta do laço de eventos: a troca refaz o estilo da janela inteira, o do botão clicado também.
        QObject::connect(shell, &LiveShell::themeSwitchRequested, shell,
                         [](QWidget* button) { SwitchLightDarkFrom(*button); }, Qt::QueuedConnection);
        QObject::connect(shell, &LiveShell::arrangementChanged, shell,
                         [&window, shell]() { KeepArrangement(window, *shell); });
    }
    ApplyColorsOf(*spec);
    shell->SetSpec(*spec);
    shell->setProperty(kSourceProperty, requested);
    LOG_INFO("Interface", "Janela montada por zonas: {}", spec->name.toStdString());
    return shell;
}

} // namespace Draw::Zones
