#include "menu_icons.hpp"

#include "../common/stroke_icon.hpp"
#include "../theme/fields/menu_field.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QAction>
#include <QMenu>
#include <QMenuBar>

namespace Draw {

namespace {

struct MenuIcon {
    const char* action;   // objectName no startmain.ui
    const char* path;     // caixa de 24 × 24
};

// Marcáveis (P&B, réguas, guias) ficam de fora: a marca delas ocupa o lugar do ícone.
constexpr MenuIcon kMenuIcons[] = {
    {"actionNovo", "M6 3h8l4 4v14H6zM14 3v4h4M12 11v6M9 14h6"},
    {"actionAbrir", "M3 19V6h6l2 2h9v3M3 19l3-8h16l-3 8z"},
    {"actionImportarImagem", "M12 3v10M8 9l4 4 4-4M4 15v5h16v-5"},
    {"actionSalvar", "M4 4h13l3 3v13H4zM8 4v5h7V4M8 20v-6h8v6"},
    {"actionExportarImagem", "M12 14V3M8 7l4-4 4 4M4 14v6h16v-6"},
    {"actionDesfazer", "M9 7l-5 5 5 5M4 12h11a4 4 0 0 1 0 8"},
    {"actionRefazer", "M15 7l5 5-5 5M20 12H9a4 4 0 0 0 0 8"},
    {"actionRecortar", "M6 15a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM18 15a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM7.5 15.5L17 3M16.5 15.5L7 3"},
    {"actionCopiar", "M9 8h11v13H9zM15 8V3H4v13h5"},
    {"actionColar", "M8 5H5v16h14V5h-3M8 3h8v4H8z"},
    {"actionTransformacaoLivre", "M6 6h12v12H6zM4 4h4v4H4zM16 4h4v4h-4zM4 16h4v4H4zM16 16h4v4h-4z"},
    {"actionPreferencias", "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5"},
    {"actionSelecionarTudo", "M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4M8 8h8v8H8z"},
    {"actionPreencherSelecao", "M4 12l8-8 7 7-8 8zM12 4L9 1M5 12h13M20 15c1 2 2 3 2 4a2 2 0 0 1-4 0c0-1 1-2 2-4z"},
    {"actionNovaCamada", "M11 5l8 4.5-8 4.5-8-4.5zM3 14l8 4.5 3-1.7M18 14v6M15 17h6"},
    {"actionNovoGrupo", "M3 19V6h6l2 2h9v11zM12 11v5M9.5 13.5h5"},
    {"actionMesclarAbaixo", "M12 3v10M8 9l4 4 4-4M4 17h16M4 21h16"},
    {"actionExcluirCamada", "M4 7h16M9 7V4h6v3M6 7l1 14h10l1-14M10 11v6M14 11v6"},
    {"actionTamanhoDoCanvas", "M4 4h16v16H4zM8 12V8h4M16 12v4h-4"},
    {"actionRecortarSelecao", "M7 2v15h15M2 7h15v15"},
    {"actionBrilhoContraste", "M12 4a8 8 0 1 0 0 16zM12 4a8 8 0 0 1 0 16"},
    {"actionMatizSaturacao", "M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"},
    {"actionDesfoqueGaussiano", "M12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6zM12 3v1M12 20v1M3 12h1M20 12h1M5.6 5.6l.7.7M17.7 17.7l.7.7M18.4 5.6l-.7.7M6.3 17.7l-.7.7"},
    {"actionZoomIn", "M10 4a6 6 0 1 0 0 12 6 6 0 0 0 0-12zM15 15l5 5M10 7.5v5M7.5 10h5"},
    {"actionZoomOut", "M10 4a6 6 0 1 0 0 12 6 6 0 0 0 0-12zM15 15l5 5M7.5 10h5"},
    {"actionBoasVindas", "M12 4l2.4 5.2 5.6.6-4.2 3.8 1.2 5.6-5-2.9-5 2.9 1.2-5.6L4 9.8l5.6-.6z"},
    {"actionSobre_o_Programa", "M12 4a8 8 0 1 0 0 16 8 8 0 0 0 0-16zM12 11v5M12 8v.01"},
};

const char* PathOf(const QAction& action) {
    for (const MenuIcon& icon : kMenuIcons) {
        if (action.objectName() == QLatin1String(icon.action)) {
            return icon.path;
        }
    }
    return nullptr;
}

void AddIcons(const QMenu& menu) {
    for (QAction* action : menu.actions()) {
        const char* path = PathOf(*action);
        if (!path) {
            continue;
        }
        // Tirado de vez no Soft Graphite: mesmo escondido, o Qt guardaria a coluna dos ícones.
        const auto follow = [action, path]() {
            const bool shown = ThemeFields::HasRoomyMenus(Theme::Active());
            action->setIcon(shown ? ThemedStrokeIcon(QLatin1String(path)) : QIcon());
        };
        follow();
        LiveTheme::OnChange(*action, follow);
    }
}

} // namespace

void InstallMenuIcons(QMenuBar& bar) {
    for (const QAction* top : bar.actions()) {
        if (const QMenu* menu = top->menu()) {
            AddIcons(*menu);
        }
    }
}

} // namespace Draw
