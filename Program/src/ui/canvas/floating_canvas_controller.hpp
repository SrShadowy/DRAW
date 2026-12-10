#pragma once

#include <QString>

class StartMain;

namespace Draw {

class Canvas;
class FloatingCanvasHost;

// F11b — desanexo por aba. Orquestra as janelas flutuantes por documento.
//
// Invariantes:
//  - Existe UM CanvasWidget (vivo). Ele mora na janela do documento ativo
//    (`doc_tabs_->currentIndex()`, que continua sendo a unica fonte do documento ativo).
//  - Aba destacada continua na QTabBar, apenas OCULTA: o indice de `docs_` nunca diverge do da aba.
//  - Janela fora de foco mostra o retrato do ultimo quadro; foco ou clique a torna a viva
//    (equivale a trocar de aba: paineis, atalhos, Coop e menus seguem sem religacao).
class FloatingCanvasController {
public:
    static bool FloatDocument(StartMain& window, int index);
    static void DockDocument(StartMain& window, int index);
    static void DockAll(StartMain& window);

    // Chamado por OnTabChanged ANTES de SetCanvas: leva o CanvasWidget para a janela do documento.
    static void PlaceCanvasForDocument(StartMain& window, int index);
    // Antes de um documento sair de `docs_` (fechar/substituir): reencaixa e destroi a janela dele.
    static void ForgetDocument(StartMain& window, int index);
    // Proxima aba ativa depois de fechar `closed_index` (`docs_` ja sem ela).
    [[nodiscard]] static int PickIndexAfterClose(const StartMain& window, int closed_index,
                                                 int active_before);
    // Clique no retrato da area central: volta a editar o documento encaixado.
    static void ActivateMainArea(StartMain& window);

    [[nodiscard]] static int IndexOfCanvas(const StartMain& window, const Canvas* canvas);
    [[nodiscard]] static int IndexOfHost(const StartMain& window, const FloatingCanvasHost* host);
    [[nodiscard]] static int VisibleTabCount(const StartMain& window);

private:
    static FloatingCanvasHost* EnsureHost(StartMain& window, int index);
    static void ActivateHost(StartMain& window, FloatingCanvasHost* host);
    static void MoveCanvasToMain(StartMain& window);
    static void SetTabHidden(StartMain& window, int index, bool hidden);
    [[nodiscard]] static int NearestVisibleTab(const StartMain& window, int index);
    static void UpdateMainArea(StartMain& window);
    static void NotifyChanged(StartMain& window);
};

} // namespace Draw
