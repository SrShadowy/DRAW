#pragma once

#include "../../io/workspace_profile_io.hpp"
#include <cstdint>

class StartMain;

namespace Draw {

// F9b/F9c — amarra os perfis de layout (WorkspaceProfileStore) ao estado vivo da janela:
//  - reforca os ganchos de "algo mudou" (docks, visibilidade, aba/cor) para gravarem no perfil ativo;
//  - restaura a visibilidade do perfil ativo depois de mudancas que o Qt nao cobre (ex.: TAB);
//  - aplica o "always on top" do canvas flutuante vindo das preferencias (F9c).
class WorkspaceProfilesUi {
public:
    // Conecta os ganchos. Idempotente: chamar duas vezes nao duplica conexoes.
    static void Install(StartMain& window);
    static void Uninstall(StartMain& window);

    // F9c: o TAB esconde/reexibe a HUD. Ao sair do modo imersivo, a visibilidade volta a ser a
    // do PERFIL ATIVO (nao a capturada no TAB), para que um painel escondido nas Preferencias
    // nunca ressuscite. Chamado por StartMain::ToggleImmersiveMode ao voltar.
    static void RestoreActiveProfileVisibility(StartMain& window);

    // F9c: aplica `floating_always_on_top` da preferencia em todas as janelas flutuantes vivas e
    // registra o valor para as futuras.
    static void ApplyFloatingAlwaysOnTop(StartMain& window);

    // F9b: grava o estado atual (layout + visibilidade) no perfil ativo. Chamado nos mesmos
    // pontos que ja agendam draw_layout.bin.
    static void PersistActiveProfile(StartMain& window);

    // F9b: avisa a QuickBar (seletor de Layout) que a lista mudou.
    static void RefreshProfileSelector(StartMain& window);
};

} // namespace Draw
