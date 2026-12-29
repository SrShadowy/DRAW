// F9b/F9c — perfis de layout na StartMain real: restaurar saveState() byte a byte, TAB
// respeitando o perfil ativo e o dialogo de Preferencias (checkboxes de visibilidade).
// Separado de test_workspace_profiles.cpp (teto G5); o conteudo puro de io/store fica la.
#include "../src/io/layout_state_io.hpp"
#include "../src/io/workspace_profile_io.hpp"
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
#include <QMenuBar>
#include <QMetaObject>
#include <QStandardPaths>
#include <QString>
#include <QTabWidget>
#include <QTimer>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

// Tamanho de janela que cabe ate na tela virtual do offscreen (800x800), para que o clamp
// anti-offscreen de ApplySnapshot nunca redimensione a janela no meio de um teste.
constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr int kPreferencesTabs = 6;   // Geral, Tema, Painéis, Atalhos, Caneta e teclas, Desempenho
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

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestMainWindowProfileRestore();
    TestTabRestoresActiveProfileVisibility();
    TestPreferencesDialogVisibility();

    std::cout << "[PASS] WorkspaceProfilesUi: all 3 checks passed." << std::endl;
    return 0;
}
