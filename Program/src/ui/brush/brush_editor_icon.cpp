// F34b/F34f — aba "Barra de ferramentas": ícone de identificação do pincel (arte do tema ou imagem
// própria, importada ou desenhada) e atalho de teclado. Só interface: não muda o traço.
#include "brush_editor_dialog.hpp"
#include "brush_icon_dialog.hpp"
#include "brush_icon_factory.hpp"
#include "brush_icon_options.hpp"
#include "brush_shortcuts.hpp"
#include "ui_brush_editor_dialog.h"
#include "../shortcuts/shortcut_actions.hpp"
#include "../shortcuts/shortcut_registry.hpp"
#include "../common/ui_text.hpp"

#include <QFile>
#include <QFileDialog>
#include <QKeySequenceEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QString>
#include <utility>

namespace Draw {

// F34b: a entrada "Imagem própria" só existe quando o preset tem imagem; a seleção mostra o
// que o preset guarda hoje (chave do tema, imagem própria ou a amostra do traço).
void BrushEditorDialog::SyncIconCombo() {
    const QSignalBlocker block(ui_->comboIcon);
    const QString image_data = QString::fromLatin1(kBrushIconImageData);
    const int previous_image = ui_->comboIcon->findData(image_data);
    if (previous_image >= 0) {
        ui_->comboIcon->removeItem(previous_image);
    }
    QString wanted = QString::fromStdString(preset_.icon_key);
    if (!preset_.icon_image.empty() && preset_.icon_key.empty()) {
        ui_->comboIcon->insertItem(1, BrushIconFactory::GetCustomPresetIcon(preset_.icon_image),
                                   tr("Imagem própria"), image_data);
        wanted = image_data;
    }
    const int index = ui_->comboIcon->findData(wanted);
    ui_->comboIcon->setCurrentIndex(index >= 0 ? index : 0);
}

void BrushEditorDialog::OnIconChanged() {
    const QString data = ui_->comboIcon->currentData().toString();
    if (data == QString::fromLatin1(kBrushIconPickData)) {
        PickIconImage();
        return;
    }
    if (data == QString::fromLatin1(kBrushIconDrawData)) {
        DrawIconImage();
        return;
    }
    if (data == QString::fromLatin1(kBrushIconImageData)) {
        return;   // a imagem já está no preset
    }
    preset_.icon_key = data.toStdString();
    preset_.icon_image.clear();
    SyncIconCombo();   // tira a entrada "Imagem própria" quando ela deixou de valer
}

void BrushEditorDialog::PickIconImage() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Escolher ícone do pincel"), QString(),
        tr("Imagens (*.png *.jpg *.jpeg *.bmp *.gif *.svg)"));
    if (path.isEmpty()) {
        SyncIconCombo();   // desistiu: volta à escolha de antes
        return;
    }
    QFile file(path);
    const auto too_big = static_cast<qint64>(kBrushPresetMaxIconBytes);
    if (!file.open(QIODevice::ReadOnly) || file.size() > too_big) {
        QMessageBox::warning(this, tr("Ícone do pincel"),
                             tr("Não foi possível ler a imagem, ou ela passa de %1 KB.")
                                 .arg(static_cast<qulonglong>(kBrushPresetMaxIconBytes / 1024)));
        SyncIconCombo();
        return;
    }
    const QByteArray raw = file.readAll();
    std::vector<uint8_t> bytes(raw.begin(), raw.end());
    if (!BrushIconFactory::IsPresetImageValid(bytes)) {
        QMessageBox::warning(this, tr("Ícone do pincel"),
                             tr("O arquivo escolhido não é uma imagem que o DRAW consiga desenhar."));
        SyncIconCombo();
        return;
    }
    preset_.icon_image = std::move(bytes);
    preset_.icon_key.clear();
    SyncIconCombo();
}

// F34: o ícone desenhado é guardado como a imagem importada; abrir de novo continua o desenho.
void BrushEditorDialog::DrawIconImage() {
    BrushIconDialog dialog(preset_.icon_image, this);
    if (dialog.exec() == QDialog::Accepted) {
        preset_.icon_image = dialog.PngBytes();
        preset_.icon_key.clear();
    }
    SyncIconCombo();
}

// F34f: o atalho do pincel precisa ser único: combinação reservada, ação do app (as teclas
// vigentes, já com as trocas das Preferências) ou atalho de outro pincel recusam o OK, em vez de virar uma tecla ambígua e morta.
bool BrushEditorDialog::ApplyToolbarShortcut() {
    const QKeySequence shortcut = ui_->editShortcut->keySequence();
    if (shortcut.isEmpty()) {
        preset_.toolbar_shortcut.clear();
        return true;
    }
    if (ShortcutRegistry::IsReserved(shortcut)) {
        QMessageBox::warning(this, tr("Atalho do pincel"),
                             tr("Tab e Espaço são reservados para navegar no documento."));
        return false;
    }
    const QString typed = shortcut.toString(QKeySequence::NativeText);
    const ShortcutRegistry defaults;
    const ShortcutRegistry& registry = shortcut_registry_ ? *shortcut_registry_ : defaults;
    if (const auto action = registry.Find(shortcut)) {
        QMessageBox::warning(this, tr("Atalho do pincel"),
                             tr("\"%1\" já é o atalho de \"%2\".")
                                 .arg(typed, UiText::tr(InfoOf(*action).label)));
        return false;
    }
    const std::string own_id = preset_.id.empty() ? preset_.name : preset_.id;
    if (const BrushPreset* other = FindBrushByShortcut(shortcut, own_id)) {
        QMessageBox::warning(this, tr("Atalho do pincel"),
                             tr("\"%1\" já é o atalho do pincel \"%2\".")
                                 .arg(typed, QString::fromStdString(other->name)));
        return false;
    }
    preset_.toolbar_shortcut = shortcut.toString(QKeySequence::PortableText).toStdString();
    return true;
}

} // namespace Draw
