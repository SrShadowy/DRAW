#include "recent_files_menu.hpp"
#include "startmain.h"
#include "../document/document_controller.hpp"
#include <QCoreApplication>
#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>

namespace Draw {

namespace {

// Texto da linha: posição (vira a tecla de acesso), nome do arquivo e a pasta onde ele está.
QString EntryLabel(int position, const QString& path) {
    const QFileInfo info(path);
    // "&" no nome viraria tecla de acesso do menu: dobrar mostra o caractere.
    const QString name = info.fileName().replace('&', "&&");
    const QString folder = QDir::toNativeSeparators(info.absolutePath()).replace('&', "&&");
    return QString("&%1  %2 — %3").arg(position).arg(name, folder);
}

void OpenRecent(StartMain& window, const QString& path) {
    if (!QFileInfo::exists(path)) {
        window.SettingsStore().RemoveRecentFile(path);
        QMessageBox::warning(&window, QCoreApplication::translate("RecentFilesMenu", "Abrir recente"),
                             QCoreApplication::translate("RecentFilesMenu", "O arquivo não está mais neste lugar e foi tirado da lista:\n") + path);
        return;
    }
    DocumentController::OpenFilePath(window, path);
}

void Rebuild(StartMain& window, QMenu& menu) {
    menu.clear();
    const std::vector<std::string>& paths = window.SettingsStore().Settings().recent_files.paths;
    int position = 0;
    for (const std::string& stored : paths) {
        const QString path = QString::fromStdString(stored);
        QAction* action = menu.addAction(EntryLabel(++position, path));
        action->setToolTip(path);
        QObject::connect(action, &QAction::triggered, &window, [&window, path]() {
            OpenRecent(window, path);
        });
    }
    menu.addSeparator();
    QAction* clear = menu.addAction(QCoreApplication::translate("RecentFilesMenu", "&Limpar lista"));
    clear->setObjectName(kRecentFilesClearName);
    QObject::connect(clear, &QAction::triggered, &window, [&window]() {
        window.SettingsStore().ClearRecentFiles();
    });
    menu.setEnabled(!paths.empty());
}

} // namespace

void RecentFilesMenu::Install(StartMain& window, QMenu& file_menu, QAction* before) {
    auto* menu = new QMenu(QCoreApplication::translate("RecentFilesMenu", "Abrir &recente"), &file_menu);
    menu->setObjectName(kRecentFilesMenuName);
    menu->setToolTipsVisible(true);
    file_menu.insertMenu(before, menu);

    const auto rebuild = [&window, menu]() {
        Rebuild(window, *menu);
    };
    QObject::connect(&window.SettingsStore(), &UserSettingsStore::recentFilesChanged, menu, rebuild);
    // "Restaurar padrões" e a troca das preferências chegam por settingsChanged.
    QObject::connect(&window.SettingsStore(), &UserSettingsStore::settingsChanged, menu, rebuild);
    // As preferências podem ser lidas do disco depois de o menu existir: confere ao abrir o Arquivo.
    QObject::connect(&file_menu, &QMenu::aboutToShow, menu, rebuild);
    rebuild();
}

} // namespace Draw
