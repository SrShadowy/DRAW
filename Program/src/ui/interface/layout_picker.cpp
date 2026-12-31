#include "layout_picker.hpp"

#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "../tool_panels/quick_bar_widget.hpp"
#include "interface_choice.hpp"
#include "interface_file.hpp"
#include "interface_startup.hpp"
#include "live_shell.hpp"
#include <QInputDialog>
#include <QMessageBox>
#include <QTimer>

namespace Draw::Zones {

namespace {

// Os pedidos na ordem da lista: outra interface pode ser salva entre mostrar e escolher.
constexpr char kListedProperty[] = "listedInterfaces";

} // namespace

bool RefreshLayoutPicker(StartMain& window) {
    LiveShell* shell = InstalledShell(window);
    if (!shell) {
        return false;
    }
    std::vector<InterfaceSpec> choices = FactoryInterfaces();
    for (InterfaceSpec& saved : LoadSaved()) {
        choices.push_back(std::move(saved));
    }
    QStringList names;
    QStringList requests;
    for (const InterfaceSpec& choice : choices) {
        if (HasMenu(choice)) {
            names << ShownName(choice);
            requests << RequestFor(choice);
        }
    }
    shell->setProperty(kListedProperty, requests);
    window.GetQuickBarWidget()->SetProfileNames(names, static_cast<int>(requests.indexOf(InstalledRequest(window))));
    return true;
}

bool PickLayout(StartMain& window, int index) {
    LiveShell* shell = InstalledShell(window);
    if (!shell) {
        return false;
    }
    const QString request = shell->property(kListedProperty).toStringList().value(index);
    // Na volta do laço de eventos: a lista clicada é uma das peças que a troca desmonta.
    QTimer::singleShot(0, shell, [&window, request]() {
        if (!UseInterface(window, request)) {
            RefreshLayoutPicker(window);   // apagada por fora: sai da lista
        }
    });
    return true;
}

bool AskAndSaveLayout(StartMain& window) {
    if (!InstalledShell(window)) {
        return false;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(&window, UiText::tr("Salvar layout como"), UiText::tr("Nome:"),
                                               QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return true;
    }
    QString error;
    if (!SaveArrangementAs(window, name, &error)) {
        QMessageBox::warning(&window, UiText::tr("Não deu para salvar"), error);
    }
    return true;
}

} // namespace Draw::Zones
