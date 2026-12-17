#pragma once

#include "../../io/layout_state_io.hpp"
#include "../../io/workspace_profile_io.hpp"

class StartMain;

namespace Draw {

class WindowLayoutBuilder {
public:
    static constexpr int32_t kDefaultCanvasWidth = 1920;
    static constexpr int32_t kDefaultCanvasHeight = 1080;
    static constexpr double kDefaultCanvasDpi = 300.0;
    static constexpr int kDefaultStabilizerLevel = 3;
    static constexpr int kToolPanelMinWidth = 230;
    static constexpr int kZoomSliderMinPercent = 10;
    static constexpr int kZoomSliderMaxPercent = 800;
    static constexpr int kZoomSliderDefaultPercent = 100;
    static constexpr int kZoomSliderWidth = 80;
    static constexpr int kTabIconSize = 12;   // botão de destacar na aba "Recentes"
    static constexpr int kRecentColorsDockHeight = 170;   // três linhas de amostras e a paleta
    static constexpr int kFitButtonWidth = 22;
    static constexpr int kFitButtonHeight = 18;
    static constexpr float kPercentScale = 100.0f;
    // Tamanho da janela de fabrica (default do layout de fabrica). Nomeado: usado pelo
    // "Restaurar Default" e pelos testes; mudar aqui muda o Default em toda a aplicacao.
    static constexpr int32_t kDefaultWindowWidth = 1400;
    static constexpr int32_t kDefaultWindowHeight = 900;

    static void SetupCentralLayout(StartMain& window);
    static void SetupDocks(StartMain& window);
    // Estabilizador, Básico e Mais: partes do painel de ferramentas em painéis próprios.
    static void SetupBrushPartDocks(StartMain& window);
    static void SetupRecentColorsDock(StartMain& window);
    // As cores recentes moram no painel próprio enquanto ele está aberto; fechado, voltam a ser uma
    // aba do painel de cor (com o botão de tirar dali).
    static void PlaceRecentColors(StartMain& window);
    static void GiveRecentColorsRoom(StartMain& window);
    // Alturas de fábrica da coluna da esquerda (cada painel com a do seu conteúdo); 1º show, sem
    // layout salvo.
    static void ApplyFactoryDockHeights(StartMain& window);
    static void SetupStatusBar(StartMain& window);
    static void UpdateMemoryStatus(StartMain& window);
    static void ConnectLayoutPersistence(StartMain& window);
    static void DisconnectLayoutPersistence(StartMain& window);
    [[nodiscard]] static LayoutSnapshot CaptureSnapshot(const StartMain& window);
    static void ApplySnapshot(StartMain& window, const LayoutSnapshot& snapshot);

    // F9b: layout de fabrica (o que "Restaurar Default" reaplica), independente do usuario/arquivo.
    [[nodiscard]] static LayoutSnapshot FactorySnapshot();
    // F9b/F9c: visibilidade por componente que o Qt::saveState() nao cobre.
    [[nodiscard]] static uint16_t CaptureVisibility(const StartMain& window);
    static void ApplyVisibility(StartMain& window, uint16_t visible_components);
};

} // namespace Draw
