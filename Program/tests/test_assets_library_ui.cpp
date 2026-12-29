// F40d — interface das paletas nomeadas (combo, amostras e lista) e da biblioteca de texturas
// (importar imagem, renomear, tags, salvar na pasta e usar no pincel).
#include "../src/io/texture_library.hpp"
#include "../src/io/palette_library.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/brush/texture_library_dialog.hpp"
#include "../src/ui/workspace/user_settings_store.hpp"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

void Settle() {
    for (int i = 0; i < 3; ++i) {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

QToolButton* FindSwatch(ColorPaletteWidget& widget, const QString& tooltip) {
    for (QToolButton* swatch : widget.findChildren<QToolButton*>()) {
        if (swatch->toolTip() == tooltip) {
            return swatch;
        }
    }
    return nullptr;
}

void TestNamedPaletteWidget() {
    std::cout << "[1] paleta nomeada: combo, amostras e estado dos botoes..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    UserSettingsStore store;
    store.Initialize(dir.path());
    UserSettings settings;
    settings.palette.recent_colors = {Color32(99, 99, 99, 255)};
    PaletteAsset first;
    first.id = "quentes";
    first.name = "Quentes";
    first.colors = {Color32(11, 22, 33, 255)};
    PaletteAsset second;
    second.id = "frias";
    second.name = "Frias";
    second.colors = {Color32(44, 55, 66, 255)};
    store.SetSettings(settings);
    PaletteLibrary library;
    library.palettes = {first, second};
    store.UpdatePaletteLibrary(library);
    // As paletas são da pessoa: "Restaurar padrões" não as apaga, e outra janela as lê do disco.
    store.ResetToDefaults();
    assert(store.Palettes() == library);
    UserSettingsStore reopened;
    reopened.Initialize(dir.path());
    assert(reopened.Palettes() == library);

    ColorPaletteWidget widget(store);
    widget.resize(360, 600);
    widget.show();
    Settle();

    auto* combo = widget.findChild<QComboBox*>(QStringLiteral("namedPaletteCombo"));
    assert(combo != nullptr);
    assert(combo->count() == 2);
    assert(combo->itemText(0) == QStringLiteral("Quentes"));
    assert(combo->itemText(1) == QStringLiteral("Frias"));
    assert(combo->currentIndex() == 0);

    bool picked = false;
    Color32 got;
    QObject::connect(&widget, &ColorPaletteWidget::colorPicked, &widget,
                     [&picked, &got](Color32 c) {
                         picked = true;
                         got = c;
                     });
    QToolButton* swatch = FindSwatch(widget, QStringLiteral("R11 G22 B33"));
    assert(swatch != nullptr);
    swatch->click();
    Settle();
    assert(picked && got == Color32(11, 22, 33, 255));

    // Trocar a paleta no combo troca as amostras mostradas.
    combo->setCurrentIndex(1);
    Settle();
    assert(FindSwatch(widget, QStringLiteral("R44 G55 B66")) != nullptr);
    assert(FindSwatch(widget, QStringLiteral("R11 G22 B33")) == nullptr);

    // Sem paletas, os botoes que dependem de uma selecao ficam desligados.
    store.UpdatePaletteLibrary(PaletteLibrary{});
    Settle();
    assert(combo->count() == 0);
    for (const char* name : {"btnRenamePalette", "btnTagsPalette", "btnDeletePalette",
                             "btnExportPalette"}) {
        auto* button = widget.findChild<QPushButton*>(QString::fromLatin1(name));
        assert(button != nullptr && !button->isEnabled());
    }
    auto* new_button = widget.findChild<QPushButton*>(QStringLiteral("btnNewPalette"));
    assert(new_button != nullptr && new_button->isEnabled());
    widget.hide();
}

void TestTextureLibraryDialog() {
    std::cout << "[2] biblioteca de texturas: importar, editar, recarregar e usar..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const std::string old_config = BrushManager::ConfigDirectory();
    BrushManager::SetConfigDirectory(dir.path().toStdString());

    const QString image_path = dir.filePath(QStringLiteral("grao.png"));
    QImage image(24, 16, QImage::Format_Grayscale8);
    image.fill(200);
    assert(image.save(image_path));

    TextureLibraryDialog dialog;
    dialog.ImportTextureFile(image_path);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("textureList"));
    auto* name_edit = dialog.findChild<QLineEdit*>(QStringLiteral("textureName"));
    auto* tags_edit = dialog.findChild<QLineEdit*>(QStringLiteral("textureTags"));
    auto* save_button = dialog.findChild<QPushButton*>(QStringLiteral("textureSave"));
    assert(list && name_edit && tags_edit && save_button);
    assert(list->count() == 1);
    assert(dialog.Textures().size() == 1);
    assert(dialog.Textures().front().HasMask());

    name_edit->setText(QStringLiteral("Grão fino"));
    tags_edit->setText(QStringLiteral("papel, grao"));
    save_button->click();
    Settle();
    assert(list->count() == 1);
    assert(dialog.Textures().front().name == "Grão fino");
    assert(dialog.Textures().front().tags ==
           std::vector<std::string>({"papel", "grao"}));

    // Reabrir lê da pasta o que ficou gravado.
    TextureLibraryDialog reopened;
    assert(reopened.Textures().size() == 1);
    assert(reopened.Textures().front().name == "Grão fino");
    assert(reopened.Textures().front().tags ==
           std::vector<std::string>({"papel", "grao"}));
    assert(reopened.Textures().front().mask->Width() == 24 &&
           reopened.Textures().front().mask->Height() == 16);

    // "Usar neste pincel" entrega a textura escolhida ao editor.
    bool used = false;
    std::string used_id;
    TextureLibraryDialog chooser(nullptr, [&used, &used_id](const TextureAsset& asset) {
        used = true;
        used_id = asset.id;
        assert(asset.HasMask());
    });
    assert(chooser.Textures().size() == 1);
    auto* use_button = chooser.findChild<QPushButton*>(QStringLiteral("textureUse"));
    assert(use_button != nullptr && !use_button->isHidden());
    use_button->click();
    Settle();
    assert(used && used_id == chooser.Textures().front().id);

    BrushManager::SetConfigDirectory(old_config);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestNamedPaletteWidget();
    TestTextureLibraryDialog();
    std::cout << "[PASS] AssetsLibraryUi: all 2 checks passed." << std::endl;
    return 0;
}
