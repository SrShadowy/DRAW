#pragma once

class QAction;
class QMenu;
class StartMain;

namespace Draw {

// Nome de objeto do submenu e da ação de limpar (para os atalhos de menu e os testes acharem).
inline constexpr char kRecentFilesMenuName[] = "menuAbrirRecente";
inline constexpr char kRecentFilesClearName[] = "actionLimparRecentes";

// F50 — submenu "Abrir recente" do menu Arquivo: os últimos arquivos abertos, salvos ou importados
// (lista do settings.bin), o mais recente em cima, e "Limpar lista". Arquivo que não está mais no
// lugar sai da lista com um aviso, sem tentar abrir.
class RecentFilesMenu {
public:
    // Cria o submenu em `file_menu`, antes de `before`, e o mantém em dia com a lista.
    static void Install(StartMain& window, QMenu& file_menu, QAction* before);
};

} // namespace Draw
