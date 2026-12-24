// F50 — "Abrir recente": a lista no settings.bin (ordem, repetição, teto, arquivo corrompido) e o
// submenu do menu Arquivo na janela real (abrir e importar alimentam a lista, arquivo sumido sai
// com aviso, limpar, e a lista volta na próxima abertura).
#include "../src/io/file_manager.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/main_window/recent_files_menu.hpp"
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"
#include "kra_fixture.hpp"

#include <QApplication>
#include <QFile>
#include <QImage>
#include <QMenu>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDocSize = 64;
constexpr int kImageSize = 16;

void TestListRules() {
    std::cout << "[1] lista: o mais recente em cima, sem repetir, com teto..." << std::endl;
    RecentFilesData recent;
    UserSettingsRecentIO::Add(recent, "/a.draw");
    UserSettingsRecentIO::Add(recent, "/b.draw");
    UserSettingsRecentIO::Add(recent, "/a.draw");                       // volta para o topo
    assert((recent.paths == std::vector<std::string>{"/a.draw", "/b.draw"}));
    UserSettingsRecentIO::Add(recent, "");                              // vazio não entra
    UserSettingsRecentIO::Add(recent, std::string(kMaxRecentPathBytes + 1, 'x'));   // longo demais
    assert(recent.paths.size() == 2);

    for (uint32_t i = 0; i < kMaxRecentFiles + 3; ++i) {
        UserSettingsRecentIO::Add(recent, "/doc" + std::to_string(i) + ".draw");
    }
    assert(recent.paths.size() == kMaxRecentFiles);
    assert(recent.paths.front() == "/doc" + std::to_string(kMaxRecentFiles + 2) + ".draw");

    UserSettingsRecentIO::Remove(recent, recent.paths.front());
    assert(recent.paths.size() == kMaxRecentFiles - 1);
}

void TestSettingsRoundTrip(const QString& dir) {
    std::cout << "[2] settings.bin guarda a lista (com acento); pedaco corrompido nao derruba o resto..." << std::endl;
    const std::string path = (dir + "/roundtrip.bin").toStdString();
    UserSettings in;
    in.history_max_steps = 250;
    in.recent_files.paths = {"/home/arte/ilustração çã.draw", "/tmp/b.sai2"};
    assert(UserSettingsIO::Save(path, in));

    UserSettings out;
    assert(UserSettingsIO::Load(path, out));
    assert(out.recent_files == in.recent_files);
    assert(out.history_max_steps == 250);

    // Estraga o último byte (dentro do apêndice de recentes, o último do arquivo).
    {
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekg(-1, std::ios::end);
        const char last = static_cast<char>(file.get());
        file.seekp(-1, std::ios::end);
        file.put(static_cast<char>(last ^ 0x5A));
    }
    UserSettings damaged;
    assert(UserSettingsIO::Load(path, damaged));
    assert(damaged.recent_files.paths.empty());                         // só a lista se perde
    assert(damaged.history_max_steps == 250);
}

QString WriteDocument(const QString& dir, const char* name) {
    const QString path = dir + "/" + name;
    Canvas canvas(kDocSize, kDocSize, 72);
    canvas.GetLayer(0)->Grid().SetPixel(1, 1, Color32(200, 30, 30, 255));
    FileManager manager;
    assert(IsOk(manager.SaveDocument(path.toStdString(), canvas)));
    return path;
}

// Os caminhos que o submenu mostra, de cima para baixo (a dica de cada linha é o caminho inteiro).
std::vector<QString> MenuPaths(StartMain& window) {
    auto* menu = window.findChild<QMenu*>(kRecentFilesMenuName);
    assert(menu != nullptr);
    std::vector<QString> paths;
    for (QAction* action : menu->actions()) {
        if (!action->isSeparator() && action->objectName() != kRecentFilesClearName) {
            paths.push_back(action->toolTip());
        }
    }
    return paths;
}

QAction* MenuEntry(StartMain& window, const QString& path) {
    for (QAction* action : window.findChild<QMenu*>(kRecentFilesMenuName)->actions()) {
        if (action->toolTip() == path) {
            return action;
        }
    }
    return nullptr;
}

// Fecha o aviso modal que vai aparecer na próxima volta do laço de eventos. Devolve por referência
// se algum apareceu.
void CloseNextModal(bool& seen) {
    QTimer::singleShot(0, [&seen]() {
        if (QWidget* modal = QApplication::activeModalWidget()) {
            seen = true;
            modal->close();
        }
    });
}

void TestMenuOnRealWindow(const QString& dir) {
    std::cout << "[3] janela real: abrir e importar alimentam o submenu; sumido sai com aviso..." << std::endl;
    const QString a = WriteDocument(dir, "a.draw");
    const QString b = WriteDocument(dir, "b com espaço.draw");
    const QString image = dir + "/ref.png";
    QImage pixels(kImageSize, kImageSize, QImage::Format_RGBA8888);
    pixels.fill(Qt::red);
    assert(pixels.save(image));

    {
        StartMain window;
        window.SettingsStore().ClearRecentFiles();
        auto* menu = window.findChild<QMenu*>(kRecentFilesMenuName);
        assert(menu != nullptr && !menu->isEnabled());                  // lista vazia: submenu apagado

        assert(DocumentController::OpenFilePath(window, a));
        assert(DocumentController::OpenFilePath(window, b));
        assert((MenuPaths(window) == std::vector<QString>{b, a}));
        assert(menu->isEnabled());

        MenuEntry(window, a)->trigger();                                // abrir pelo submenu
        QApplication::processEvents();
        assert((MenuPaths(window) == std::vector<QString>{a, b}));

        assert(DocumentController::ImportImageAsLayer(window, image));
        assert((MenuPaths(window) == std::vector<QString>{image, a, b}));

        // Arquivo apagado: sai da lista com aviso, sem abrir nada nem travar.
        assert(QFile::remove(a));
        bool warned = false;
        CloseNextModal(warned);
        MenuEntry(window, a)->trigger();
        QApplication::processEvents();
        assert(warned);
        assert((MenuPaths(window) == std::vector<QString>{image, b}));
    }

    // A lista volta na próxima abertura.
    StartMain window;
    assert((MenuPaths(window) == std::vector<QString>{image, b}));

    auto* clear = window.findChild<QAction*>(kRecentFilesClearName);
    assert(clear != nullptr);
    clear->trigger();
    assert(MenuPaths(window).empty());
    assert(!window.findChild<QMenu*>(kRecentFilesMenuName)->isEnabled());
    assert(window.SettingsStore().Settings().recent_files.paths.empty());

    // "Restaurar padrões" não apaga o histórico de arquivos (é dado do usuário, como as cores).
    window.SettingsStore().AddRecentFile(b);
    window.SettingsStore().ResetToDefaults();
    assert(MenuPaths(window) == std::vector<QString>{b});
    window.SettingsStore().ClearRecentFiles();
}

// Abrir um arquivo com pedaços ilegíveis ou que o DRAW não faz: o documento abre e a pessoa é avisada.
void TestOpenWarnings(const QString& dir) {
    std::cout << "[4] arquivo danificado ou aberto em parte: avisa com o nome do que faltou..." << std::endl;
    const QString path = dir + "/estragado.kra";
    KraFixture::WriteBytes(path.toStdString(), KraFixture::Document(
        "<layer name=\"Rosto\" nodetype=\"paintlayer\" filename=\"layer1\"/>"
        "<layer name=\"Brilho\" nodetype=\"paintlayer\" filename=\"layer3\" compositeop=\"pin_light\"/>"
        "<layer name=\"Texto\" nodetype=\"shapelayer\" filename=\"layer2\"/>",
        {{"proj/layers/layer1", {1, 2, 3}}, {"proj/layers/layer3", KraFixture::RawTile({1, 2, 3, 255})}}));
    StartMain window;
    QStringList titles;
    QString texts;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&]() {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            titles << box->windowTitle();
            texts += box->text();
            box->close();
        }
    });
    closer.start(5);
    const bool opened = DocumentController::OpenFilePath(window, path);
    assert(opened);
    const bool all = DrawTest::WaitFor([&]() { return titles.size() == 3; }, 5000);
    assert(all);
    titles.sort();
    assert((titles == QStringList{"Arquivo aberto em parte", "Arquivo danificado", "Mesclagem diferente do original"}));
    assert(texts.contains("Rosto (camada)") && texts.contains("Brilho (modo Luz do pino") && texts.contains("Texto (camada vetorial)"));
    window.SettingsStore().ClearRecentFiles();
}

} // namespace

int main(int argc, char** argv) {
    // Pasta de dados própria: outros testes rodam em paralelo e gravam o settings.bin deles.
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    TestListRules();
    TestSettingsRoundTrip(temp_home.path());
    TestMenuOnRealWindow(temp_home.path());
    TestOpenWarnings(temp_home.path());

    std::cout << "[PASS] RecentFilesUi: all 4 checks passed." << std::endl;
    return 0;
}
