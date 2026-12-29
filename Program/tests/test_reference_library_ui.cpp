// F40e — biblioteca de referências na janela: importar, nome/tags, busca e filtro, arrasto para o
// quadro/canvas (URL aceita pelos dois) e caminho sumido mostrando a miniatura com aviso.
#include "../src/ui/dialogs/reference_library_dialog.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/dialogs/reference_window_io.hpp"
#include "../src/ui/canvas/canvas_drop_handler.hpp"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

void Settle() {
    for (int i = 0; i < 3; ++i) {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

void TestReferenceLibraryDialog() {
    std::cout << "[1] biblioteca de referências: importar, buscar, arrastar e caminho sumido..."
              << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString refs_dir = dir.filePath(QStringLiteral("references"));
    const QString image_a = dir.filePath(QStringLiteral("maos.png"));
    const QString image_b = dir.filePath(QStringLiteral("paisagem.png"));
    QImage a(320, 180, QImage::Format_RGBA8888);
    a.fill(QColor(200, 80, 40));
    assert(a.save(image_a));
    QImage b(120, 240, QImage::Format_RGBA8888);
    b.fill(QColor(30, 90, 200));
    assert(b.save(image_b));

    QImage opened;
    int opened_count = 0;
    ReferenceLibraryDialog dialog(
        refs_dir,
        [&opened, &opened_count](const QImage& image) {
            opened = image;
            ++opened_count;
        });
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("referenceList"));
    auto* search = dialog.findChild<QLineEdit*>(QStringLiteral("referenceSearch"));
    auto* tag_filter = dialog.findChild<QComboBox*>(QStringLiteral("referenceTagFilter"));
    auto* name_edit = dialog.findChild<QLineEdit*>(QStringLiteral("referenceName"));
    auto* tags_edit = dialog.findChild<QLineEdit*>(QStringLiteral("referenceTags"));
    auto* save_button = dialog.findChild<QPushButton*>(QStringLiteral("referenceSave"));
    auto* open_button = dialog.findChild<QPushButton*>(QStringLiteral("referenceOpen"));
    auto* warning = dialog.findChild<QLabel*>(QStringLiteral("referenceWarning"));
    assert(list && search && tag_filter && name_edit && tags_edit && save_button &&
           open_button && warning);

    dialog.ImportPath(image_a);
    dialog.ImportPath(image_b);
    Settle();
    assert(dialog.Assets().size() == 2);
    assert(list->count() == 2);
    assert(dialog.Assets().front().HasThumbnail());
    assert(dialog.Assets().front().thumb_width <= kReferenceThumbMaxSide);
    assert(dialog.Assets().front().thumb_height <= kReferenceThumbMaxSide);

    // Editar nome e tags da segunda imagem (selecionada ao importar).
    list->setCurrentRow(1);
    Settle();
    name_edit->setText(QStringLiteral("Paisagem azul"));
    tags_edit->setText(QStringLiteral("fundo, paisagem"));
    save_button->click();
    Settle();
    assert(dialog.Assets()[1].name == "Paisagem azul");
    assert(dialog.Assets()[1].tags == std::vector<std::string>({"fundo", "paisagem"}));

    // Busca e filtro por tag.
    search->setText(QStringLiteral("azul"));
    Settle();
    assert(list->count() == 1);
    search->clear();
    Settle();
    assert(list->count() == 2);
    assert(tag_filter->count() == 3);   // "Todas as tags" + fundo + paisagem
    const int fundo = tag_filter->findText(QStringLiteral("fundo"));
    assert(fundo > 0);
    tag_filter->setCurrentIndex(fundo);
    Settle();
    assert(list->count() == 1);
    tag_filter->setCurrentIndex(0);
    Settle();
    assert(list->count() == 2);

    // Arrasto: URL local aceita pelo board e pelo canvas.
    list->setCurrentRow(1);
    Settle();
    std::unique_ptr<QMimeData> mime(dialog.CreateDragMime());
    assert(mime != nullptr && mime->hasUrls());
    assert(ReferenceWindowIo::CanAccept(mime.get()));
    assert(CanvasDropHandler::CanAccept(mime.get()));

    // Abrir no quadro entrega a imagem real.
    open_button->click();
    Settle();
    assert(opened_count == 1 && opened.width() == 120 && opened.height() == 240);

    // Caminho sumido: mostra a miniatura e um aviso; abrir usa a miniatura; não trava.
    assert(QFile::remove(image_b));
    dialog.Reload();
    Settle();
    list->setCurrentRow(1);
    Settle();
    assert(!warning->text().isEmpty());
    std::unique_ptr<QMimeData> gone(dialog.CreateDragMime());
    assert(gone != nullptr && !gone->hasUrls());   // nada de arrastar caminho inexistente
    open_button->click();
    Settle();
    assert(opened_count == 2);
    assert(!opened.isNull() && opened.width() <= kReferenceThumbMaxSide);
    assert(!warning->text().isEmpty());

    // O quadro de referências tem o botão que abre a biblioteca.
    reference_window window;
    auto* library_button = window.findChild<QPushButton*>(QStringLiteral("btnReferenceLibrary"));
    assert(library_button != nullptr);
    window.KeepBoardIn(refs_dir);
    window.show();
    // Aberta, ela não bloqueia o quadro nem o canvas: sem isso o arrasto não tem onde soltar.
    QTimer::singleShot(0, []() {
        if (QWidget* modal = QApplication::activeModalWidget()) {
            modal->close();
            assert(false && "a biblioteca de referências não pode ser modal");
        }
    });
    library_button->click();
    Settle();
    auto* library = window.findChild<ReferenceLibraryDialog*>();
    assert(library != nullptr && library->isVisible() && !library->isModal());
    library_button->click();
    Settle();
    assert(window.findChildren<ReferenceLibraryDialog*>().size() == 1);   // uma só
    window.hide();
    Settle();
    assert(window.findChild<ReferenceLibraryDialog*>() == nullptr);   // some junto com o quadro
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestReferenceLibraryDialog();
    std::cout << "[PASS] ReferenceLibraryUi: 1 check passed." << std::endl;
    return 0;
}
