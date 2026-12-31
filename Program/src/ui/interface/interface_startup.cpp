#include "interface_startup.hpp"

#include "../../core/base/logger.hpp"
#include "../main_window/startmain.h"
#include "interface_file.hpp"
#include "live_shell.hpp"
#include <QMenu>
#include <QWidget>

namespace Draw::Zones {

namespace {

std::optional<InterfaceSpec> FindRequested(const QString& requested) {
    if (const InterfaceSpec* factory = FindFactory(requested)) {
        return *factory;
    }
    QString error;
    std::optional<InterfaceSpec> spec = LoadInterface(requested, &error);
    if (!spec) {
        LOG_WARN("Interface", "'{}' não é uma interface de fábrica (classico, estudio, essencial, imersivo) nem "
                              "um arquivo que dê para usar: {}. Abrindo como sempre.",
                 requested.toStdString(), error.toStdString());
    }
    return spec;
}

// "Trocar de interface" sem o Criador: as de fábrica e as que o usuário salvou.
void OfferInterfaces(LiveShell& shell, QWidget& anchor) {
    QMenu menu(&anchor);
    std::vector<InterfaceSpec> choices = FactoryInterfaces();
    for (InterfaceSpec& saved : LoadSaved()) {
        choices.push_back(std::move(saved));
    }
    for (const InterfaceSpec& choice : choices) {
        QAction* action = menu.addAction(choice.name);
        action->setCheckable(true);
        action->setChecked(choice.name == shell.Spec().name);
        // Na volta do laço de eventos: o botão clicado é uma das peças que a troca desmonta.
        QObject::connect(action, &QAction::triggered, &shell, [&shell, choice]() { shell.SetSpec(choice); },
                         Qt::QueuedConnection);
    }
    menu.exec(anchor.mapToGlobal(QPoint(0, anchor.height())));
}

} // namespace

QString RequestedInterface() {
    return qEnvironmentVariable(kInterfaceEnvVar).trimmed();
}

LiveShell* InstallInterface(StartMain& window, const QString& requested) {
    if (requested.isEmpty()) {
        return nullptr;
    }
    const std::optional<InterfaceSpec> spec = FindRequested(requested);
    if (!spec) {
        return nullptr;
    }
    LiveShell* shell = LiveShell::Install(window);
    shell->SetSpec(*spec);
    QObject::connect(shell, &LiveShell::interfacePickRequested, shell,
                     [shell](QWidget* anchor) { OfferInterfaces(*shell, *anchor); });
    LOG_INFO("Interface", "Janela montada por zonas: {}", spec->name.toStdString());
    return shell;
}

} // namespace Draw::Zones
