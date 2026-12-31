// A parte da janela que grava e lê: salvar, importar, exportar, apagar e deixar em uso no DRAW.
#include "creator_window.hpp"
#include "ui_creator_window.h"

#include "../common/ui_text.hpp"
#include "creator_tabs.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_file.hpp"
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <optional>
#include <utility>

namespace Draw::Creator {

using namespace Draw::Zones;

bool CreatorWindow::SaveAs(const QString& name) {
    model_.Rename(name);
    InterfaceSpec spec = model_.Spec();
    if (spec.IsFactory()) {   // salvar uma de fábrica sem mexer: guarda como cópia
        model_.Edit([](InterfaceSpec& s) { s.based_on = s.name; });
        spec = model_.Spec();
    }
    QString error;
    const bool saved = SaveInterface(PathFor(spec.name), spec, &error);
    if (saved) {
        tabs_->RefreshGallery();
        emit this->saved(PathFor(spec.name));
        statusBar()->showMessage(HasMenu(spec) ? UiText::tr("\"%1\" salva.").arg(spec.name)
                                               : UiText::tr("\"%1\" salva, mas sem o menu o DRAW não a usa.").arg(spec.name),
                                 kMessageMs);
    } else {
        QMessageBox::warning(this, UiText::tr("Não deu para salvar"), error);
    }
    return saved;
}

void CreatorWindow::Save() {
    const InterfaceSpec& spec = model_.Spec();
    if (!spec.IsFactory() && QFile::exists(PathFor(spec.name))) {
        SaveAs(spec.name);   // já tem nome no disco: salva por cima, sem perguntar
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, UiText::tr("Salvar interface"), UiText::tr("Nome:"),
                                               QLineEdit::Normal,
                                               spec.IsFactory() ? UiText::tr("Meu %1").arg(spec.name) : spec.name, &ok);
    if (!ok || name.trimmed().isEmpty()) {
        return;
    }
    if (QFile::exists(PathFor(name.trimmed()))) {
        const auto answer = QMessageBox::question(this, UiText::tr("Salvar interface"),
                                                  UiText::tr("Já existe \"%1\". Trocar por esta?").arg(name.trimmed()));
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    SaveAs(name);
}

void CreatorWindow::Import() {
    const QString path = QFileDialog::getOpenFileName(this, UiText::tr("Importar interface"), {},
                                                      UiText::tr("Interfaces (*.interface)"));
    if (!path.isEmpty()) {
        ImportFrom(path);
    }
}

void CreatorWindow::ImportFrom(const QString& path) {
    QString error;
    std::optional<InterfaceSpec> spec = LoadInterface(path, &error);
    if (!spec) {
        QMessageBox::warning(this, UiText::tr("Não deu para abrir"), error);
        return;
    }
    const std::optional<InterfaceSpec> mine = LoadInterface(PathFor(spec->name));
    if (!mine || !mine->SameDesign(*spec)) {
        const QString asked = std::exchange(spec->name, FreeName(spec->name));
        if (spec->name != asked) {
            statusBar()->showMessage(UiText::tr("Você já tem uma \"%1\". Esta entrou como \"%2\".").arg(asked, spec->name),
                                     kMessageMs);
        }
    }
    model_.Open(*spec);
}

void CreatorWindow::Export() {
    QString path = QFileDialog::getSaveFileName(this, UiText::tr("Exportar interface"),
                                                model_.Spec().name + kInterfaceSuffix,
                                                UiText::tr("Interfaces (*.interface)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!SaveInterface(path, model_.Spec(), &error)) {
        QMessageBox::warning(this, UiText::tr("Não deu para exportar"), error);
    }
}

void CreatorWindow::AskDelete(const QString& name) {
    const auto answer = QMessageBox::question(this, UiText::tr("Apagar interface"),
                                              UiText::tr("Apagar \"%1\"? Não dá para desfazer.").arg(name));
    if (answer == QMessageBox::Yes) {
        if (!QFile::remove(PathFor(name))) {
            QMessageBox::warning(this, UiText::tr("Não deu para apagar"), PathFor(name));
        }
        tabs_->RefreshGallery();
    }
}

void CreatorWindow::PickInterface(QWidget* anchor) {
    QMenu menu;
    std::vector<InterfaceSpec> all = FactoryInterfaces();
    for (InterfaceSpec& saved : LoadSaved()) {
        all.push_back(std::move(saved));
    }
    for (const InterfaceSpec& spec : all) {
        connect(menu.addAction(ShownName(spec)), &QAction::triggered, this, [this, spec]() { model_.Open(spec); },
                Qt::QueuedConnection);
    }
    menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height())));
}

// A mesma escolha das Preferências do DRAW: a sua vai pelo nome, então precisa estar salva.
bool CreatorWindow::KeepInUse() {
    if (!model_.Spec().IsFactory() && !SaveAs(model_.Spec().name)) {
        return false;
    }
    QString error;
    if (!RememberInterface(RequestFor(model_.Spec()), &error)) {
        QMessageBox::warning(this, UiText::tr("Não deu para gravar"), error);
        return false;
    }
    in_use_ = model_.Spec();
    emit used(RequestFor(in_use_));
    return true;
}

bool CreatorWindow::HasUnsavedWork() const {
    const InterfaceSpec& spec = model_.Spec();
    if (spec.IsFactory()) {
        return false;
    }
    const std::optional<InterfaceSpec> on_disk = LoadInterface(PathFor(spec.name));
    return !on_disk || !on_disk->SameDesign(spec);
}

void CreatorWindow::closeEvent(QCloseEvent* event) {
    if (HasUnsavedWork()) {
        const auto answer = QMessageBox::question(this, UiText::tr("Fechar o Criador"),
                                                  UiText::tr("Salvar \"%1\" antes de fechar?").arg(model_.Spec().name),
                                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        const bool leave = answer == QMessageBox::Discard ||
                           (answer == QMessageBox::Save && SaveAs(model_.Spec().name));
        if (!leave) {
            event->ignore();
            return;
        }
    }
    QMainWindow::closeEvent(event);
}

} // namespace Draw::Creator
