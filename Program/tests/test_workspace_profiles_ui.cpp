// F9b/F9c — perfis de layout na StartMain real: restaurar saveState() byte a byte, TAB
// respeitando o perfil ativo e o dialogo de Preferencias (checkboxes de visibilidade).
// Separado de test_workspace_profiles.cpp (teto G5); o conteudo puro de io/store fica la.
#include "../src/io/layout_state_io.hpp"
#include "../src/io/workspace_profile_io.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/ui/dialogs/new_canvas_dialog.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/workspace/window_layout_builder.hpp"
#include "../src/ui/workspace/workspace_profile_store.hpp"
#include "../src/ui/workspace/workspace_profiles_ui.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDockWidget>
#include <QFile>
#include <QImage>
#include <QMenuBar>
#include <QMetaObject>
#include <QRadioButton>
#include <QStandardPaths>
#include <QString>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <filesystem>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

// Tamanho de janela que cabe ate na tela virtual do offscreen (800x800), para que o clamp
// anti-offscreen de ApplySnapshot nunca redimensione a janela no meio de um teste.
constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr int kPreferencesTabs = 8;   // Geral, Tela inicial, Interface, Tema, Painéis, Atalhos, Caneta e teclas, Desempenho
// Diferenca de largura usada para provar que a geometria volta (cabe na tela virtual).
constexpr int kTestResizeDelta = 90;

void ResetLayoutFiles() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QFile::remove(dir + "/draw_layout.bin");
    QFile::remove(dir + "/workspaces.bin");
}

// Teste 6 — F9c ponta a ponta na StartMain. O perfil ativo acompanha o estado vivo (e o que
// signfica "workspace"): salvar cria um retrato; trocar de perfil devolve saveState() byte a byte
// e a visibilidade por componente; mudar o layout com outro perfil ativo nao contamina o salvo; e
// num restart o perfil ativo continua escondendo o painel que estava escondido.
// A janela do teste cabe na tela de proposito: o clamp anti-offscreen de ApplySnapshot (que impede
// a janela de nascer fora do monitor) redimensionaria a janela e alteraria os docks no meio do teste.
void TestMainWindowProfileRestore() {
    std::cout << "[6] perfil salvo restaura saveState() byte a byte e visibilidade..." << std::endl;
    ResetLayoutFiles();

    QByteArray saved_state;
    uint16_t saved_visible = 0;
    uint32_t test_index = WorkspaceProfileIO::kNoProfile;
    {
        StartMain window;
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();

        auto* scratch = window.findChild<QDockWidget*>("DockScratchpad");
        assert(scratch);
        scratch->hide();
        QApplication::processEvents();
        assert(!scratch->isVisible());
        // De novo, já sem o Rascunho: com fontes largas (Wine) a janela nasce maior que o pedido e que a
        // tela, e a volta ao perfil a traria para o mínimo de agora.
        window.resize(kTestWindowWidth, kTestWindowHeight);
        QApplication::processEvents();

        test_index = window.SaveCurrentAsProfile("Teste");
        assert(test_index != WorkspaceProfileIO::kNoProfile);
        saved_state = window.saveState();
        saved_visible = WindowLayoutBuilder::CaptureVisibility(window);

        // Troca para o Default e muda TUDO: reexibe o Rascunho e redimensiona a janela.
        assert(window.ApplyWorkspaceProfile(0));
        QApplication::processEvents();
        scratch->show();
        window.resize(kTestWindowWidth - kTestResizeDelta, kTestWindowHeight);
        QApplication::processEvents();
        assert(scratch->isVisible());

        // Volta ao perfil salvo: geometria e visibilidade exatas, sem contaminacao do Default.
        assert(window.ApplyWorkspaceProfile(test_index));
        QApplication::processEvents();
        assert(!scratch->isVisible());
        assert(window.saveState() == saved_state);
        assert(WindowLayoutBuilder::CaptureVisibility(window) == saved_visible);
        assert(window.ProfileStore().ActiveIndex() == test_index);
    }
    {
        // Restart: o perfil ativo (Teste) e reaplicado e o Rascunho continua escondido.
        StartMain window;
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        auto* scratch = window.findChild<QDockWidget*>("DockScratchpad");
        assert(scratch);
        assert(!scratch->isVisible());
        const WorkspaceProfile* active = window.ProfileStore().ActiveProfile();
        assert(active && active->name == "Teste");
    }
}

// Teste 7 — TAB (F10) sai do modo imersivo respeitando o perfil ativo (F9c).
void TestTabRestoresActiveProfileVisibility() {
    std::cout << "[7] TAB nao ressuscita painel escondido no perfil ativo..." << std::endl;
    ResetLayoutFiles();

    StartMain window;
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* scratch = window.findChild<QDockWidget*>("DockScratchpad");
    assert(scratch);
    // Esconde o Rascunho e grava no perfil ativo (Default).
    scratch->hide();
    QApplication::processEvents();
    WorkspaceProfilesUi::PersistActiveProfile(window);
    assert(!scratch->isVisible());

    const bool in = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    assert(in);
    QApplication::processEvents();
    assert(window.IsImmersiveMode());
    const bool out = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    assert(out);
    QApplication::processEvents();
    assert(!window.IsImmersiveMode());
    assert(!scratch->isVisible());   // continua escondido: veio do perfil, nao do TAB
}

// Teste 8 — dialogo "Preferencias...": abre com as 5 secoes e o checkbox de visibilidade
// controla o componente na janela e grava no perfil ativo (F9b, requisito dos checkboxes).
void TestPreferencesDialogVisibility() {
    std::cout << "[8] Preferencias: checkboxes de visibilidade gravam no perfil ativo..." << std::endl;
    ResetLayoutFiles();

    StartMain window;
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    bool saw_dialog = false;
    bool saw_all_tabs = false;
    bool menu_hid = false;
    bool mask_persisted = false;
    QTimer::singleShot(30, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) {
            return;
        }
        saw_dialog = true;
        auto* tabs = dialog->findChild<QTabWidget*>();
        saw_all_tabs = tabs && tabs->count() == kPreferencesTabs;

        // Checkbox "Barra de menus" desmarcado esconde o menu e grava a mascara no perfil ativo.
        QCheckBox* menu_check = nullptr;
        for (QCheckBox* check : dialog->findChildren<QCheckBox*>()) {
            if (check->text().contains("menus")) {
                menu_check = check;
                break;
            }
        }
        if (menu_check) {
            menu_check->setChecked(false);
            QApplication::processEvents();
            menu_hid = !window.menuBar()->isVisible();
            const WorkspaceProfile* active = window.ProfileStore().ActiveProfile();
            mask_persisted = active &&
                (active->visible_components & ToMask(ComponentVisibility::Menu)) == 0;
        }
        dialog->reject();
    });

    PreferencesDialog::Show(window);
    assert(saw_dialog);
    assert(saw_all_tabs);
    assert(menu_hid);
    assert(mask_persisted);
}

void WriteStartup(StartupOpenMode mode, const std::string& recent = {}) {
    UserSettingsStore store;
    store.Initialize();
    UserSettings settings;
    settings.startup.open = mode;
    if (!recent.empty()) {
        settings.recent_files.paths = {recent};
    }
    store.SetSettings(settings);
}

QTabBar* DocTabs(StartMain& window) {
    return window.findChild<QTabBar*>("DocTabBar");
}

// Teste 9 — a aba "Tela inicial" e o que abre ao iniciar: nada, novo canvas (aceito e cancelado
// cai no padrão), canvas padrão e último trabalho (arquivo existente e arquivo sumido).
void TestStartupModes() {
    std::cout << "[9] tela inicial: nada, novo canvas, canvas padrao e ultimo trabalho..." << std::endl;
    WriteStartup(StartupOpenMode::DefaultCanvas);
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(window.ActiveCanvas());
        assert(DocTabs(window) && DocTabs(window)->count() == 1);
        assert(window.GetCanvasWidget()->isVisible());
        assert(!window.findChild<QLabel*>("emptyDocumentLabel")->isVisible());
    }
    WriteStartup(StartupOpenMode::Nothing);
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(!window.ActiveCanvas());
        assert(DocTabs(window) && DocTabs(window)->count() == 0);
        assert(!window.GetCanvasWidget()->isVisible());
        assert(window.findChild<QLabel*>("emptyDocumentLabel")->isVisible());
        assert(!DocumentController::SaveFile(window));
        assert(!DocumentController::SaveFileAs(window));
        DocumentController::OpenDefaultCanvas(window);
        QApplication::processEvents();
        assert(window.ActiveCanvas() && DocTabs(window)->count() == 1);
        assert(window.GetCanvasWidget()->isVisible());
        assert(!window.findChild<QLabel*>("emptyDocumentLabel")->isVisible());
        const QAction* save = window.findChild<QAction*>("actionSalvar");
        assert(save && save->isEnabled());
    }
    WriteStartup(StartupOpenMode::NewCanvasDialog);
    {
        StartMain window;
        bool saw_dialog = false;
        QTimer::singleShot(0, [&]() {
            auto* dialog = qobject_cast<NewCanvasDialog*>(QApplication::activeModalWidget());
            if (dialog) {
                saw_dialog = true;
                dialog->reject();
            }
        });
        window.show();
        QApplication::processEvents();
        assert(saw_dialog);
        assert(window.ActiveCanvas());
        assert(window.ActiveCanvas()->Width() == WindowLayoutBuilder::kDefaultCanvasWidth &&
               window.ActiveCanvas()->Height() == WindowLayoutBuilder::kDefaultCanvasHeight);
        assert(DocTabs(window)->count() == 1);
    }
    {
        StartMain window;
        bool saw_dialog = false;
        QTimer::singleShot(0, [&]() {
            auto* dialog = qobject_cast<NewCanvasDialog*>(QApplication::activeModalWidget());
            if (dialog) {
                saw_dialog = true;
                dialog->accept();
            }
        });
        window.show();
        QApplication::processEvents();
        assert(saw_dialog);
        assert(window.ActiveCanvas() && DocTabs(window)->count() == 1);
    }
    const std::filesystem::path work =
        std::filesystem::temp_directory_path() / "draw_test_startup_last.draw";
    {
        Canvas saved(320, 200, 300.0);
        saved.SetModified(false);
        assert(IsOk(DrawIO::Save(work.string(), saved)));
    }
    WriteStartup(StartupOpenMode::LastWork, work.string());
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(window.ActiveCanvas());
        assert(window.ActiveCanvas()->Width() == 320 && window.ActiveCanvas()->Height() == 200);
        assert(DocTabs(window)->count() == 1);
    }
    std::filesystem::remove(work);
    WriteStartup(StartupOpenMode::LastWork, work.string());
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(window.ActiveCanvas());
        assert(window.ActiveCanvas()->Width() == WindowLayoutBuilder::kDefaultCanvasWidth);
        assert(DocTabs(window)->count() == 1);
    }
    // A imagem importada depois também entra nos recentes, mas o último trabalho é o desenho.
    const std::filesystem::path photo = std::filesystem::temp_directory_path() / "draw_test_startup_photo.png";
    {
        Canvas saved(320, 200, 300.0);
        const Status written = DrawIO::Save(work.string(), saved);
        assert(IsOk(written));
        QImage image(50, 40, QImage::Format_RGB32);
        image.fill(Qt::red);
        const bool stored = image.save(QString::fromStdString(photo.string()));
        assert(stored);
        UserSettingsStore store;
        store.Initialize();
        UserSettings settings;
        settings.startup.open = StartupOpenMode::LastWork;
        settings.recent_files.paths = {photo.string(), work.string()};
        store.SetSettings(settings);
    }
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(window.ActiveCanvas() && window.ActiveCanvas()->Width() == 320);
    }
    // Aberto com um arquivo (duplo clique): só ele, sem segunda aba nem a janela de novo canvas.
    for (const StartupOpenMode mode : {StartupOpenMode::LastWork, StartupOpenMode::NewCanvasDialog}) {
        WriteStartup(mode, work.string());
        StartMain window;
        window.show();
        const bool opened = DocumentController::OpenFilePath(window, QString::fromStdString(work.string()));
        assert(opened);
        bool asked = false;
        QTimer::singleShot(0, [&]() {
            if (QWidget* dialog = QApplication::activeModalWidget()) {
                asked = true;
                dialog->close();
            }
        });
        QApplication::processEvents();
        assert(!asked && DocTabs(window)->count() == 1 && window.ActiveCanvas()->Width() == 320);
    }
    std::filesystem::remove(work);
    std::filesystem::remove(photo);
    // A aba nova grava a escolha pelo OK.
    WriteStartup(StartupOpenMode::DefaultCanvas);
    {
        StartMain window;
        window.show();
        QApplication::processEvents();
        QTimer::singleShot(0, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            assert(dialog);
            auto* last = dialog->findChild<QRadioButton*>("startupLastWork");
            assert(last);
            last->setChecked(true);
            dialog->accept();
        });
        assert(PreferencesDialog::Show(window));
        assert(window.SettingsStore().Settings().startup.open == StartupOpenMode::LastWork);
    }
    WriteStartup(StartupOpenMode::DefaultCanvas);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestMainWindowProfileRestore();
    TestTabRestoresActiveProfileVisibility();
    TestPreferencesDialogVisibility();
    TestStartupModes();

    std::cout << "[PASS] WorkspaceProfilesUi: all 4 checks passed." << std::endl;
    return 0;
}
