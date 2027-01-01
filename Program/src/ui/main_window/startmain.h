#pragma once

#include <optional>
#include <functional>
#include <QMainWindow>
#include <QPointer>
#include <QDockWidget>
#include <QToolBar>
#include <QTabWidget>
#include <QLabel>
#include <QTabBar>
#include <QSlider>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMoveEvent>
#include <QResizeEvent>
#include <QByteArray>
#include <array>
#include <memory>
#include <utility>
#include <vector>
#include "../../core/canvas/canvas.hpp"
#include "../../brush/brush_engine.hpp"
#include "../../render/renderer.hpp"
#include "../../io/file_manager.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../color/color_wheel_widget.hpp"
#include "../color/color_sliders_widget.hpp"
#include "../color/scratchpad_widget.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../canvas/navigator_widget.hpp"
#include "../tool_panels/quick_bar_widget.hpp"
#include "../document/autosave_manager.hpp"
#include "../workspace/workspace_layout_store.hpp"
#include "../workspace/user_settings_store.hpp"
#include "../workspace/workspace_profile_store.hpp"
#include "../shortcuts/shortcut_registry.hpp"

class QMessageBox;
class reference_window;

namespace Draw {
class MenuBuilder;
class KeymapManager;
class WindowLayoutBuilder;
class DocumentController;
class CanvasDropHandler;
class FloatingCanvasHost;
class FloatingCanvasController;
class CanvasSnapshotView;
class WorkspaceProfilesUi;
class ColorPaletteWidget;
class HistoryPanelWidget;
class RecentColorTracker;
class ReferenceDesk;
}

QT_BEGIN_NAMESPACE
namespace Ui {
class StartMain;
}
QT_END_NAMESPACE

class StartMain : public QMainWindow {
    Q_OBJECT
    friend class Draw::MenuBuilder;
    friend class Draw::KeymapManager;
    friend class Draw::WindowLayoutBuilder;
    friend class Draw::DocumentController;
    friend class Draw::CanvasDropHandler;
    friend class Draw::FloatingCanvasHost;
    friend class Draw::FloatingCanvasController;

public:
    explicit StartMain(QWidget *parent = nullptr);
    ~StartMain() override;

    [[nodiscard]] std::shared_ptr<Draw::Canvas> ActiveCanvas() const noexcept {
        return canvas_;
    }
    // F21h: o coop marca o pincel do convidado (umidade e relógio só do Host).
    [[nodiscard]] Draw::BrushEngine& GetBrushEngine() noexcept { return brush_engine_; }
    [[nodiscard]] Draw::CanvasWidget* GetCanvasWidget() const noexcept {
        return canvas_widget_;
    }
    [[nodiscard]] Draw::ToolPanelWidget* GetToolPanelWidget() const noexcept {
        return tool_panel_widget_;
    }
    [[nodiscard]] Draw::QuickBarWidget* GetQuickBarWidget() const noexcept {
        return quick_bar_widget_;
    }
    [[nodiscard]] Draw::ColorWheelWidget* GetColorWheelWidget() const noexcept {
        return color_wheel_widget_;
    }
    [[nodiscard]] Draw::LayerPanelWidget* GetLayerPanelWidget() const noexcept {
        return layer_panel_widget_;
    }
    [[nodiscard]] Draw::HistoryPanelWidget* GetHistoryPanelWidget() const noexcept {
        return history_panel_widget_;
    }
    [[nodiscard]] QDockWidget* RoomDock() const noexcept { return dock_room_; }
    // O sistema está encerrando a sessão (desligar, reiniciar, sair da conta): grava já uma cópia de
    // recuperação do que não foi salvo, sem perguntar nada.
    void SaveBeforeSessionEnds();
    // A sessão do sistema acabou com o DRAW aberto: não é queda nem fechamento pelo usuário.
    [[nodiscard]] bool SessionOver() const noexcept { return session_over_; }
    [[nodiscard]] Draw::AutosaveManager* GetAutosaveManager() noexcept {
        return &autosave_manager_;
    }
    // F9a/F9b: preferencias e perfis de layout. Acessores para a UI (Preferencias/QuickBar) e testes.
    [[nodiscard]] Draw::UserSettingsStore& SettingsStore() noexcept { return settings_store_; }
    [[nodiscard]] const Draw::UserSettingsStore& SettingsStore() const noexcept { return settings_store_; }
    [[nodiscard]] Draw::WorkspaceProfileStore& ProfileStore() noexcept { return profile_store_; }
    [[nodiscard]] const Draw::WorkspaceProfileStore& ProfileStore() const noexcept { return profile_store_; }
    // F12: atalhos vigentes (padrao + overrides do settings.bin). Muda so via SettingsStore().
    [[nodiscard]] const Draw::ShortcutRegistry& Shortcuts() const noexcept { return shortcuts_; }
    // F12: a QAction passa a exibir/obedecer as combinacoes da acao (e as reaplica a cada mudanca).
    void BindMenuShortcut(Draw::ShortcutAction action, QAction* qaction);
    // F9b: aplica um perfil (layout + visibilidade) e o torna ativo. Ignora indice invalido.
    bool ApplyWorkspaceProfile(uint32_t index);
    // F9b: "Salvar layout atual como..." — snapshot do estado atual + visibilidade deste perfil.
    uint32_t SaveCurrentAsProfile(const std::string& name);
    [[nodiscard]] Draw::NavigatorWidget* GetNavigatorWidget() const noexcept {
        return navigator_widget_;
    }
    [[nodiscard]] bool IsImmersiveMode() const noexcept { return immersive_mode_; }
    // Interface por zonas (ui/interface/): os painéis encaixados saem de cena, mas o arranjo deles
    // continua gravado como estava, e o Tab passa a ser atendido por quem montou as zonas.
    void HandDockLayoutOver(std::function<void()> on_toggle_immersive);
    // O contrário, com os painéis já devolvidos à janela: eles voltam ao arranjo guardado.
    void TakeDockLayoutBack();
    [[nodiscard]] bool IsDockLayoutHandedOver() const noexcept { return kept_dock_layout_.has_value(); }
    // F10: o que a gravacao de layout/perfil deve ver. No modo imersivo a HUD so esta escondida na
    // tela; vale o estado de antes do TAB (senao um resize ou fechar grava tudo escondido).
    [[nodiscard]] bool IsShownOutsideImmersive(const QWidget* widget) const;
    [[nodiscard]] QByteArray DockStateOutsideImmersive() const;
    // F9b: true enquanto ApplySnapshot reaplica um layout (nenhuma gravacao de perfil deve sair).
    [[nodiscard]] bool IsRestoringLayout() const noexcept { return is_restoring_layout_; }
    // Todos os painéis da janela (Ferramentas, as partes do pincel, Rascunho, Cor, Cores recentes, Camadas,
    // Histórico).
    [[nodiscard]] std::vector<QDockWidget*> AllDocks() const;
    // Painel de uma parte do pincel (Estabilizador, Básico, Mais).
    [[nodiscard]] QDockWidget* BrushPartDock(Draw::ToolPanelPart part) const noexcept {
        return dock_brush_parts_[static_cast<size_t>(part)];
    }
    [[nodiscard]] QToolBar* ToolIconsBar() const noexcept { return tool_bar_; }
    // Painéis de volta ao arranjo de fábrica (o de quando a janela foi montada).
    void ArrangeDocksAsFactory();
    // F11/F11b: destaca o documento ATIVO numa janela propria. Nao cria segundo canvas.
    bool FloatCanvas();
    // Devolve o documento ativo ao layout central (idempotente).
    void DockCanvas();
    // F11b: destaca/reencaixa UMA aba; as demais seguem na janela principal.
    bool FloatDocument(int index);
    void DockDocument(int index);
    void DockAllCanvases();
    // O documento ATIVO esta destacado?
    [[nodiscard]] bool IsCanvasFloating() const noexcept;
    [[nodiscard]] bool IsDocumentFloating(int index) const noexcept;
    // Janela do documento ativo (nullptr se ele nunca foi destacado).
    [[nodiscard]] Draw::FloatingCanvasHost* GetFloatingCanvasHost() const noexcept;
    [[nodiscard]] Draw::FloatingCanvasHost* GetFloatingCanvasHost(int index) const noexcept;
    // F11: alterna canvas encaixado <-> flutuante (mesmo widget, mesmo documento).
    void ToggleFloatingCanvas();
    // F28: filtro de exibicao em preto e branco (so na vista, nunca no documento).
    void SetGrayscaleView(bool on);
    [[nodiscard]] bool IsGrayscaleView() const noexcept;
    // F25: como a máscara da camada ativa aparece no canvas (só na vista). Ligar põe o pincel nela.
    void SetMaskView(Draw::MaskView view, bool on);
    // F29: janela de referencia (imagem solta, fora do documento).
    void ToggleReferenceWindow();
    [[nodiscard]] reference_window* GetReferenceWindow() const noexcept { return reference_window_; }   // testes
    [[nodiscard]] Draw::ReferenceDesk* GetReferenceDesk() const noexcept { return reference_desk_; }         // testes
    [[nodiscard]] bool IsReferenceWindowVisible() const noexcept;

    // F51 no clique direito: espelhar/girar a folha (o mesmo caminho do menu Imagem, com desfazer).
    void ShowCanvasContextMenu(const QPoint& global_pos);

    void OnNewFile();
    void OnOpenFile();
    void OnResizeCanvas();
    void OnImportImage();
    void OnSaveFile();
    void OnSaveFileAs();
    void OnExportImage();
    void OnCloseActiveTab();
    void UpdateDocTitle(int index);
    void MarkDocumentModified(int index = -1);

signals:
    void documentTabClosed(const std::shared_ptr<Draw::Canvas>& closed_canvas);
    // F11: emitido ao soltar/reencaixar o canvas (o menu Visualizacao acompanha).
    void floatingCanvasChanged(bool floating);
    // F28: o item checkable do menu acompanha a vista ativa.
    void grayscaleViewChanged(bool on);
    void maskViewChanged(Draw::MaskView view, bool on);
    // F29: a janela pode ser fechada pelo X do sistema, nao so pelo menu.
    void referenceWindowChanged(bool visible);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void OnTabChanged(int index);
    void OnTabCloseRequested(int index);
    void OnColorChanged(Draw::Color32 color);
    // Cor acertada num seletor (roda, sliders, rascunho): também vai para as recentes, pelo tracker.
    void OnColorAdjusted(Draw::Color32 color);
    // F30: escolha do usuario (conta-gotas, janela de referencia, amostra) tambem entra nas recentes.
    void OnUserColorPicked(Draw::Color32 color);
    void OnBrushParamsChanged(const Draw::BrushParams& params);
    void OnStabilizerChanged(int level);
    void OnCursorMoved(int x, int y, float pressure);
    void OnViewportChanged(float zoom, float rotation, const QPointF& center, const QSizeF& view_size, bool flipped);
    void OnDocumentModified();
    // Slot do timer de autosave: coleta documentos sujos, avisa no overlay e salva.
    void RunAutosave();
    // startmain_emergency.cpp: a reserva de memória foi usada e não volta? Agenda a liberação.
    void CheckMemory();
    void OnMemoryLow();
    // F10: TAB alterna a HUD. Captura saveState() + visibilidade dos widgets que o
    // QMainWindow::saveState() nao cobre (menu, status, abas, QuickBar) e restaura tudo.
    void ToggleImmersiveMode();

private:
    Ui::StartMain *ui = nullptr;

    void ConnectSessionEnd();
    void RunStartupDocumentAction();
    void UpdateEmptyDocumentState();
    bool session_ending_ = false;
    bool session_over_ = false;
    bool memory_release_pending_ = false;
    QPointer<QMessageBox> memory_warning_;
    void ShareEyedropperWithReferences();   // F41b

    struct DocInfo {
        std::shared_ptr<Draw::Canvas> canvas;
        QString title;
        QString file_path;
        bool is_modified = false;
        std::shared_ptr<Draw::HistoryManager> history = std::make_shared<Draw::HistoryManager>();
        // F11b: janela propria do documento (sobrevive ao reencaixe; morre ao fechar a aba).
        Draw::FloatingCanvasHost* floating_host = nullptr;
        bool floating = false;
        // Identidade no autosave: a posição da aba muda quando outra fecha, esta não.
        int autosave_key = Draw::AutosaveManager::NextDocumentKey();
    };
    std::vector<DocInfo> docs_;

    // Subsistemas do Motor C++
    std::shared_ptr<Draw::Canvas> canvas_;
    Draw::BrushEngine brush_engine_;
    Draw::Renderer renderer_;
    Draw::FileManager file_manager_;
    Draw::AutosaveManager autosave_manager_;
    Draw::WorkspaceLayoutStore layout_store_;
    Draw::UserSettingsStore settings_store_;
    Draw::WorkspaceProfileStore profile_store_;
    Draw::ShortcutRegistry shortcuts_;
    Draw::ShortcutActionBinder shortcut_binder_;

    // Widgets da Interface Qt
    Draw::CanvasWidget* canvas_widget_ = nullptr;
    Draw::NavigatorWidget* navigator_widget_ = nullptr;
    Draw::QuickBarWidget* quick_bar_widget_ = nullptr;
    Draw::ColorWheelWidget* color_wheel_widget_ = nullptr;
    Draw::ColorSlidersWidget* color_sliders_widget_ = nullptr;
    Draw::ScratchpadWidget* scratchpad_widget_ = nullptr;
    Draw::ColorPaletteWidget* color_palette_widget_ = nullptr;
    Draw::RecentColorTracker* recent_color_tracker_ = nullptr;
    Draw::ToolPanelWidget* tool_panel_widget_ = nullptr;
    Draw::LayerPanelWidget* layer_panel_widget_ = nullptr;
    Draw::HistoryPanelWidget* history_panel_widget_ = nullptr;
    Draw::KeymapManager* keymap_manager_ = nullptr;
    reference_window* reference_window_ = nullptr;
    Draw::ReferenceDesk* reference_desk_ = nullptr;   // filha do canvas
    void EnsureReferenceWindow();
    void SyncReferenceDesk();
    QWidget* canvas_slot_ = nullptr;      // onde o canvas mora quando encaixado
    QLabel* canvas_placeholder_ = nullptr;  // aviso exibido quando TODAS as abas flutuam
    QLabel* empty_document_label_ = nullptr;  // aviso de abertura sem documento ("Nada")
    // F11b: retrato do documento encaixado enquanto o canvas vivo esta numa janela flutuante.
    Draw::CanvasSnapshotView* canvas_main_snapshot_ = nullptr;
    std::weak_ptr<Draw::Canvas> main_doc_;   // documento que a area central representa
    Draw::ViewState main_view_;              // vista da area central enquanto o canvas esta fora
    QRect last_floating_geometry_;           // ultima geometria de janela flutuante (persistida)
    QTabBar* doc_tabs_ = nullptr;
    QDockWidget* dock_tool_ = nullptr;
    QDockWidget* dock_scratchpad_ = nullptr;
    QDockWidget* dock_color_ = nullptr;
    QDockWidget* dock_recent_colors_ = nullptr;
    QDockWidget* dock_layer_ = nullptr;
    QDockWidget* dock_history_ = nullptr;
    QDockWidget* dock_room_ = nullptr;   // a sala do Draw Coop; o conteúdo é do CoopController
    std::array<QDockWidget*, Draw::kToolPanelPartCount> dock_brush_parts_{};
    QToolBar* tool_bar_ = nullptr;   // coluna de ícones das ferramentas (borda esquerda)
    QByteArray factory_dock_state_;   // arranjo de fábrica dos painéis (com as alturas do 1º show)
    bool pending_factory_dock_heights_ = true;   // sem layout salvo: alturas de fábrica no 1º show
    QTabWidget* color_tabs_ = nullptr;
    bool is_restoring_layout_ = false;
    // Presente só com a interface por zonas: o que as gravações repetem no lugar dos painéis.
    struct KeptDockLayout {
        Draw::LayoutSnapshot layout;
        uint16_t visible_components = 0;
    };
    std::optional<KeptDockLayout> kept_dock_layout_;
    std::function<void()> on_toggle_immersive_;

    bool immersive_mode_ = false;
    QByteArray immersive_saved_state_;
    std::vector<std::pair<QWidget*, bool>> immersive_visibility_;

    // Labels e Controles da Barra de Status
    QLabel* status_dim_label_ = nullptr;
    QLabel* status_zoom_label_ = nullptr;
    QSlider* status_zoom_slider_ = nullptr;
    QLabel* status_mem_label_ = nullptr;
    QLabel* status_pos_label_ = nullptr;
    QLabel* status_pres_label_ = nullptr;

    void SetupDockWidgets();
    void SetupStatusBar();
    void InitializeDefaultStateAndPersistence();
    // F34c: atalhos favoritos da barra da esquerda <-> settings.bin.
    void SetupToolStrip();
    void ConnectUiActions();
    void ConnectCanvasAndBrushSignals();
    void ConnectViewportAndMenuSignals();
    void ApplySaiStyleSheet();
    void CheckRecoverySession();

    void ApplyUserSettings();
    void ApplyHistoryLimits(Draw::HistoryManager& history) const;
    //carrega/grava os perfis e sincroniza o perfil ativo com a UI.
    void InitializeWorkspaceProfiles();
};
