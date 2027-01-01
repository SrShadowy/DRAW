// StartMain — modos de vista: canvas flutuante (F11/F11b), preto e branco (F28), janela de
// referência (F29) e modo imersivo do TAB (F10).

#include "startmain.h"
#include "../interface/interface_startup.hpp"
#include "../dialogs/reference_window.h"
#include "../references/reference_desk.hpp"
#include "../layers/layer_mask_actions.hpp"
#include "../layers/layer_panel_widget.hpp"
#include "../canvas/floating_canvas_controller.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include "../workspace/window_layout_builder.hpp"
#include <QDir>
#include <QMenuBar>
#include <QScrollArea>
#include <QStandardPaths>
#include <QStatusBar>
#include <algorithm>

bool StartMain::IsCanvasFloating() const noexcept {
    return IsDocumentFloating(doc_tabs_ ? doc_tabs_->currentIndex() : -1);
}

bool StartMain::IsDocumentFloating(int index) const noexcept {
    return index >= 0 && index < static_cast<int>(docs_.size()) && docs_[index].floating;
}

Draw::FloatingCanvasHost* StartMain::GetFloatingCanvasHost() const noexcept {
    return GetFloatingCanvasHost(doc_tabs_ ? doc_tabs_->currentIndex() : -1);
}

Draw::FloatingCanvasHost* StartMain::GetFloatingCanvasHost(int index) const noexcept {
    if (index < 0 || index >= static_cast<int>(docs_.size())) {
        return nullptr;
    }
    return docs_[index].floating_host;
}

bool StartMain::FloatCanvas() {
    return FloatDocument(doc_tabs_ ? doc_tabs_->currentIndex() : -1);
}

void StartMain::DockCanvas() {
    DockDocument(doc_tabs_ ? doc_tabs_->currentIndex() : -1);
}

bool StartMain::FloatDocument(int index) {
    return Draw::FloatingCanvasController::FloatDocument(*this, index);
}

void StartMain::DockDocument(int index) {
    Draw::FloatingCanvasController::DockDocument(*this, index);
}

void StartMain::DockAllCanvases() {
    Draw::FloatingCanvasController::DockAll(*this);
}

void StartMain::ToggleFloatingCanvas() {
    if (IsCanvasFloating()) {
        DockCanvas();
    } else {
        FloatCanvas();
    }
}

void StartMain::SetGrayscaleView(bool on) {
    if (!canvas_widget_) {
        return;
    }
    canvas_widget_->SetGrayscaleView(on);
    emit grayscaleViewChanged(canvas_widget_->IsGrayscaleView());
}

bool StartMain::IsGrayscaleView() const noexcept {
    return canvas_widget_ && canvas_widget_->IsGrayscaleView();
}

void StartMain::SetMaskView(Draw::MaskView view, bool on) {
    if (!canvas_widget_ || !canvas_widget_->GetCanvas()) {
        return;
    }
    if (on) {
        Draw::LayerMaskActions::SetPaintTarget(*layer_panel_widget_, canvas_widget_->GetCanvas()->ActiveLayer(), true);
    }
    Draw::CanvasMaskOverlay::SetOn(*canvas_widget_, view, on);
    if (view == Draw::MaskView::Tint) {
        settings_store_.UpdateMaskTint(on);
    }
    emit maskViewChanged(view, on);
}

void StartMain::EnsureReferenceWindow() {
    if (reference_window_) {
        return;
    }
    reference_window_ = new reference_window(this);
    connect(reference_window_, &reference_window::colorPicked,
            this, &StartMain::OnUserColorPicked);
    connect(reference_window_, &reference_window::colorPreviewed, this, &StartMain::OnColorChanged);
    connect(reference_window_, &reference_window::windowClosed, this, [this]() {
        emit referenceWindowChanged(false);
    });
    ShareEyedropperWithReferences();
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    reference_window_->KeepBoardIn(data.filePath(QStringLiteral("references")));
    reference_window_->OfferDock(*this, *canvas_widget_);
    if (reference_desk_) {
        reference_window_->SetDesk(*reference_desk_);
    }
}

void StartMain::ToggleReferenceWindow() {
    EnsureReferenceWindow();
    if (reference_window_->isVisible()) {
        reference_window_->hide();
        emit referenceWindowChanged(false);
    } else {
        reference_window_->SetPickMode(canvas_widget_->ActiveToolId() == Draw::ToolId::Eyedropper);
        reference_window_->show();
        reference_window_->raise();
        reference_window_->activateWindow();
        emit referenceWindowChanged(true);
    }
}

// As referências soltas em volta do desenho seguem o documento à vista e o arquivo dele.
void StartMain::SyncReferenceDesk() {
    const int index = doc_tabs_ ? doc_tabs_->currentIndex() : -1;
    if (!canvas_widget_ || index < 0 || index >= static_cast<int>(docs_.size()) || !docs_[index].canvas ||
        docs_[index].canvas != canvas_widget_->GetCanvas()) {
        return;   // no meio de uma troca de aba
    }
    if (!reference_desk_) {
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        reference_desk_ = new Draw::ReferenceDesk(*canvas_widget_, data.filePath(QStringLiteral("references/mesa")));
        connect(reference_desk_, &Draw::ReferenceDesk::colorPicked, this, &StartMain::OnUserColorPicked);
        connect(reference_desk_, &Draw::ReferenceDesk::colorPreviewed, this, &StartMain::OnColorChanged);
        connect(reference_desk_, &Draw::ReferenceDesk::detailWanted, this, [this](bool on) {
            if (!reference_window_) {   // o Detalhe é dela
                EnsureReferenceWindow();
                emit reference_desk_->detailWanted(on);
            }
        });
        connect(this, &StartMain::documentTabClosed, reference_desk_, &Draw::ReferenceDesk::Close);
        reference_desk_->SetPickProbe([this](Qt::KeyboardModifiers modifiers) {
            return canvas_widget_->ActiveToolId() == Draw::ToolId::Eyedropper ||
                   canvas_widget_->ModifierHeld(Draw::ModifierFunction::TempEyedropper, modifiers);
        });
        reference_desk_->SetGiveBack([this](const Draw::ReferenceItem& item, std::optional<QPointF> global) {
            if (!global) {
                EnsureReferenceWindow();   // pelo botão, mesmo com a janela fechada
            }
            return reference_window_ && reference_window_->Receive(item, global);
        });
        if (reference_window_) {
            reference_window_->SetDesk(*reference_desk_);
        }
    }
    reference_desk_->Open(docs_[index].canvas, docs_[index].file_path);
}

// F41b — um conta-gotas só: a ferramenta e a tecla temporária valem no canvas e nas referências, e o
// botão "Pegar cor" da janela escolhe a mesma ferramenta (desligar volta à anterior).
void StartMain::ShareEyedropperWithReferences() {
    reference_window_->SetPickKeyProbe([this](Qt::KeyboardModifiers modifiers) {
        return canvas_widget_->ModifierHeld(Draw::ModifierFunction::TempEyedropper, modifiers);
    });
    reference_window_->SetCurrentColorProbe([this] { return brush_engine_.ActiveColor(); });
    reference_window_->SetLoupeEnabled(color_wheel_widget_->LoupeEnabled());
    connect(color_wheel_widget_, &Draw::ColorWheelWidget::loupeEnabledChanged,
            reference_window_, &reference_window::SetLoupeEnabled);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::toolChanged, reference_window_, [this](Draw::ToolId id) {
        reference_window_->SetPickMode(id == Draw::ToolId::Eyedropper);
    });
    connect(reference_window_, &reference_window::pickModeChosen, this,
            [this, before = Draw::ToolId::Pen](bool on) mutable {
        if (on) {
            before = canvas_widget_->ActiveToolId();
        }
        tool_panel_widget_->SelectTool(on ? Draw::ToolId::Eyedropper : before);
    });
}

bool StartMain::IsReferenceWindowVisible() const noexcept {
    return reference_window_ && reference_window_->isVisible();
}

bool StartMain::IsShownOutsideImmersive(const QWidget* widget) const {
    if (!widget) {
        return false;
    }
    if (immersive_mode_) {
        for (const auto& [remembered, was_visible] : immersive_visibility_) {
            if (remembered == widget) {
                return was_visible;
            }
        }
    }
    return widget->isVisible();
}

std::vector<QDockWidget*> StartMain::AllDocks() const {
    std::vector<QDockWidget*> docks{dock_tool_};
    docks.insert(docks.end(), dock_brush_parts_.begin(), dock_brush_parts_.end());
    docks.insert(docks.end(), {dock_scratchpad_, dock_color_, dock_recent_colors_, dock_layer_, dock_history_, dock_room_});
    docks.erase(std::remove(docks.begin(), docks.end(), nullptr), docks.end());
    return docks;
}

void StartMain::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
    if (pending_factory_dock_heights_) {
        pending_factory_dock_heights_ = false;
        Draw::WindowLayoutBuilder::ApplyFactoryDockHeights(*this);
    }
}

void StartMain::HandDockLayoutOver(std::function<void()> on_toggle_immersive) {
    if (isVisible()) {
        // Trocada com o programa aberto: o arranjo de agora é o que tem de voltar depois.
        if (immersive_mode_) {
            ToggleImmersiveMode();
        }
        KeptDockLayout now;
        now.layout = Draw::WindowLayoutBuilder::CaptureSnapshot(*this);
        now.visible_components = Draw::WindowLayoutBuilder::CaptureVisibility(*this);
        layout_store_.SaveLayoutNow(now.layout);
        kept_dock_layout_ = std::move(now);
        on_toggle_immersive_ = std::move(on_toggle_immersive);
        return;
    }
    layout_store_.FlushPendingSave();
    // O que está GRAVADO, e não um retrato da janela: antes do primeiro show ela ainda não tem as
    // medidas nem a visibilidade de verdade. Mesma escolha de quando a janela abre.
    KeptDockLayout kept;
    const Draw::WorkspaceProfile* active = profile_store_.ActiveProfile();
    if (active) {
        kept.layout = active->layout;
        kept.visible_components = active->visible_components;
    }
    Draw::LayoutSnapshot saved;
    if (profile_store_.ActiveIndex() == 0 && layout_store_.LoadWithLegacyFallback(saved)) {
        kept.layout = saved;
    }
    kept_dock_layout_ = std::move(kept);
    on_toggle_immersive_ = std::move(on_toggle_immersive);
}

void StartMain::TakeDockLayoutBack() {
    if (!kept_dock_layout_) {
        return;
    }
    const KeptDockLayout kept = *std::exchange(kept_dock_layout_, std::nullopt);
    on_toggle_immersive_ = nullptr;
    const bool previous_guard = is_restoring_layout_;
    is_restoring_layout_ = true;
    const bool room_open = !dock_room_->isHidden();   // a sala acompanha a conexão, não o arranjo
    // Primeiro o de fábrica: põe todos na janela, também um painel que o arranjo guardado não conheça.
    ArrangeDocksAsFactory();
    // As barras à vista e tudo medido antes: as alturas guardadas valem para esta área, e não para a maior.
    Draw::WindowLayoutBuilder::ApplyVisibility(*this, kept.visible_components);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    layout()->activate();
    const std::vector<uint8_t>& state = kept.layout.qt_window_state;
    if (!state.empty()) {
        restoreState(QByteArray(reinterpret_cast<const char*>(state.data()), static_cast<qsizetype>(state.size())));
    }
    dock_room_->setVisible(room_open);
    if (kept.layout.color_tab_index < color_tabs_->count()) {
        color_tabs_->setCurrentIndex(kept.layout.color_tab_index);
    }
    Draw::WindowLayoutBuilder::ApplyVisibility(*this, kept.visible_components);
    is_restoring_layout_ = previous_guard;
    layout_store_.ScheduleSave();
}

void StartMain::ArrangeDocksAsFactory() {
    if (Draw::Zones::ArrangeAsFactory(*this)) {
        return;
    }
    if (factory_dock_state_.isEmpty() || kept_dock_layout_) {
        return;
    }
    restoreState(factory_dock_state_);
    for (QDockWidget* dock : AllDocks()) {
        // De fábrica, o Histórico e a sala ficam fechados e as cores recentes são uma aba do painel de cor.
        dock->setVisible(dock != dock_history_ && dock != dock_recent_colors_ && dock != dock_room_);
    }
    if (tool_bar_) {
        tool_bar_->show();
    }
    // Quem abriu com layout salvo nunca passou pelas alturas de fábrica: aplica aqui.
    Draw::WindowLayoutBuilder::ApplyFactoryDockHeights(*this);
    layout_store_.ScheduleSave();
}

QByteArray StartMain::DockStateOutsideImmersive() const {
    return immersive_mode_ ? immersive_saved_state_ : saveState();
}

void StartMain::ToggleImmersiveMode() {
    if (on_toggle_immersive_) {
        DockAllCanvases();   // com o canvas solto não há o que recolher em volta
        on_toggle_immersive_();
        return;
    }
    // F9c: o perfil ativo e o que o 2o TAB restaura. Um painel escondido ha pouco ainda pode
    // estar so no debounce de gravacao — fechamos a janela de perda ANTES de fotografar o estado
    // (fora da guarda, para a gravacao valer), senao o TAB ressuscitaria o painel.
    layout_store_.FlushPendingSave();

    // Esconder/reexibir docks dispara visibilityChanged -> ScheduleSave (e resize/move da janela
    // tambem agendam). is_restoring_layout_ e a guarda que ja existe para todos esses caminhos:
    // sem ela o TAB gravaria draw_layout.bin com a HUD escondida.
    const bool previous_guard = is_restoring_layout_;
    is_restoring_layout_ = true;

    if (!immersive_mode_) {
        // F11: TAB "imersa" a janela principal. Com o canvas solto nao ha o que imersar —
        // reencaixa primeiro, para o modo imersivo valer e o canvas nao sumir da vista.
        // F11b: TODAS as abas destacadas voltam (nenhuma janela flutuante sobra fora do modo).
        DockAllCanvases();

        immersive_saved_state_ = saveState();
        immersive_visibility_.clear();

        // saveState()/restoreState() cobrem docks e toolbars, mas NAO widgets filhos arbitrarios.
        // Guardamos a visibilidade deles a parte para o 2o TAB devolver exatamente o estado.
        auto remember = [this](QWidget* widget) {
            if (widget) {
                immersive_visibility_.emplace_back(widget, widget->isVisible());
            }
        };
        remember(menuBar());
        remember(statusBar());
        remember(doc_tabs_);
        remember(findChild<QScrollArea*>("QuickBarScrollArea"));
        for (QDockWidget* dock : AllDocks()) {
            remember(dock);
        }
        remember(tool_bar_);

        for (const auto& [widget, was_visible] : immersive_visibility_) {
            (void)was_visible;
            widget->hide();
        }
        if (canvas_widget_) {
            canvas_widget_->setFocus(Qt::ShortcutFocusReason);
        }
        immersive_mode_ = true;
    } else {
        restoreState(immersive_saved_state_);
        for (const auto& [widget, was_visible] : immersive_visibility_) {
            widget->setVisible(was_visible);
        }
        immersive_visibility_.clear();
        immersive_saved_state_.clear();
        immersive_mode_ = false;
        // F9c: o que volta a ser visivel e o estado do PERFIL ATIVO, nao o retrato do TAB. Um
        // painel escondido nas Preferencias nao pode ressuscitar ao sair do modo imersivo.
        Draw::WorkspaceProfilesUi::RestoreActiveProfileVisibility(*this);
    }

    is_restoring_layout_ = previous_guard;
    // Nenhum RecompositeAll(): so a visibilidade mudou, o conteudo e o mesmo (F3).
}
