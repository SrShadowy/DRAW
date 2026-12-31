#pragma once

#include "../../io/user_settings_io.hpp"
#include "../../io/workspace_profile_io.hpp"
#include "gpu_preferences_page.hpp"
#include "input_preferences_page.hpp"
#include "interface_preferences_page.hpp"
#include "shortcuts_preferences_page.hpp"
#include "theme_editor_page.hpp"
#include "theme_preview_session.hpp"
#include <QDialog>
#include <memory>
#include <utility>
#include <vector>

class QCheckBox;
class QLabel;
class StartMain;

namespace Ui {
class PreferencesDialog;
}

namespace Draw {

class UpdateChecker;
class PressurePreferencesPage;

// F9a — diálogo "Preferências..." (menu Editar / Ctrl+,). Abas: Geral, Interface (F67), Tema (editor, F16),
// Painéis (layouts e canvas em janela), Atalhos (F12), Caneta e teclas (F48/F49) e Desempenho (F64).
// O layout vive em preferences_dialog.ui; aqui só ficam o estado e a ligação com os subsistemas.
class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    explicit PreferencesDialog(StartMain& window, QWidget* parent = nullptr);
    ~PreferencesDialog() override;

    // Abre modalmente e aplica o que o usuário confirmar. Devolve true se houve "OK".
    // Layouts: já na aba que cuida deles, a das interfaces quando a janela está por zonas.
    enum class Opening { Default, Layouts };
    static bool Show(StartMain& window, Opening opening = Opening::Default);

private:
    void SetupGeneral();
    void SetupPages();
    void SetupLayouts();
    void ExplainLayoutsInZones();
    void SetupFooter();
    void LoadVisibility(int index);
    void LoadAutoShape();   // F26
    void LoadStartup();
    void CheckUpdatesNow(); // F37 (funciona com a checagem ao abrir desligada)
    void ResetToDefaults();
    void CommitChanges();
    void CommitTheme();
    void CommitInterface();   // F67
    // As cores da interface escolhida, ou o tema da página Tema.
    [[nodiscard]] bool ColorsComeFromInterface() const;
    void PreviewColors();

    StartMain& window_;
    Ui::PreferencesDialog* ui;
    UserSettings settings_;
    InterfacePreferencesPage* interface_page_ = nullptr;   // F67
    ThemeEditorPage* theme_page_ = nullptr;
    QLabel* interface_colors_note_ = nullptr;
    ShortcutsPreferencesPage* shortcuts_page_ = nullptr;
    GpuPreferencesPage* gpu_page_ = nullptr;       // F64
    InputPreferencesPage* input_page_ = nullptr;   // F48
    PressurePreferencesPage* pressure_page_ = nullptr;   // F49
    std::unique_ptr<ThemePreviewSession> theme_session_;
    UpdateChecker* update_checker_ = nullptr;
    std::vector<std::pair<ComponentVisibility, QCheckBox*>> visibility_boxes_;
};

} // namespace Draw
