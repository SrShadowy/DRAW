#include "keymap_manager.hpp"
#include "../canvas/canvas_key_handler.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../references/reference_desk.hpp"
#include "../interface/interface_startup.hpp"
#include "shortcut_registry.hpp"
#include "../tool_panels/tool_palette.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "../main_window/startmain.h"
#include <QApplication>
#include <QWidget>
#include <QWindow>
#include <QDialog>
#include <QKeyCombination>
#include <QKeySequence>
#include <optional>

namespace Draw {

namespace {

bool IsTextInputOrForeignWidget(const QWidget* widget, const StartMain* window) {
    if (!widget) {
        return false;
    }
    // F11: a janela do canvas flutuante tambem pertence a esta sessao.
    const StartMain* owner = FloatingCanvasHost::OwnerOf(widget);
    if (owner != window || widget->inherits("QDialog")) {
        return true;
    }
    return widget->inherits("QLineEdit") ||
           widget->inherits("QTextEdit") ||
           widget->inherits("QPlainTextEdit") ||
           widget->inherits("QAbstractSpinBox") ||
           widget->inherits("QComboBox") ||
           widget->inherits("QAbstractItemView");
}

bool ShouldBypassGlobalShortcuts(const StartMain* window, const QObject* watched) {
    // 1. Bloqueio estrito quando qualquer diálogo modal estiver ativo
    if (QApplication::activeModalWidget() != nullptr) {
        return true;
    }
    // 2. Janela principal (ou a flutuante do canvas) precisa estar ativa no sistema
    if (!FloatingCanvasHost::IsOwnedWindowActive(window)) {
        return true;
    }
    // 3. Objeto alvo ou foco atual pertence a diálogo, outra janela ou editor de texto
    if (watched) {
        if (watched->isWidgetType()) {
            if (IsTextInputOrForeignWidget(static_cast<const QWidget*>(watched), window)) {
                return true;
            }
        } else if (const auto* win = qobject_cast<const QWindow*>(watched)) {
            if (win != window->windowHandle()) {
                return true;
            }
        }
    }
    return IsTextInputOrForeignWidget(QApplication::focusWidget(), window);
}

// F12: a tecla do evento vira uma combinacao e o registry diz a acao. Exata primeiro; tecla unica
// (sem Ctrl/Alt) ainda dispara com Shift/Meta segurados, como antes da F12 (quem pinta segura
// Shift para reta e aperta P/B no meio). KeypadModifier nunca faz parte da combinacao.
std::optional<ShortcutAction> FindShortcutAction(const ShortcutRegistry& registry,
                                                 Qt::KeyboardModifiers mods, int key) {
    if (key == 0 || key == Qt::Key_unknown) {
        return std::nullopt;
    }
    constexpr Qt::KeyboardModifiers kComboModifiers =
        Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier;
    const Qt::KeyboardModifiers combo_mods = mods & kComboModifiers;
    const Qt::Key qt_key = static_cast<Qt::Key>(key);
    if (const auto exact = registry.Find(QKeySequence(QKeyCombination(combo_mods, qt_key)))) {
        return exact;
    }
    const bool single_key = !(combo_mods & (Qt::ControlModifier | Qt::AltModifier));
    if (single_key && combo_mods != Qt::NoModifier) {
        return registry.Find(QKeySequence(QKeyCombination(qt_key)));
    }
    // + e _ sao digitados com Shift em teclados comuns (Ctrl+Shift+= chega como Ctrl+'+'); o mesmo
    // vale para = e -. A combinacao exata (Ctrl+Shift+Z) veio antes, entao sobra o simbolo.
    const bool shifted_symbol = qt_key == Qt::Key_Plus || qt_key == Qt::Key_Equal ||
                                qt_key == Qt::Key_Minus || qt_key == Qt::Key_Underscore;
    if (shifted_symbol && (combo_mods & Qt::ShiftModifier)) {
        return registry.Find(QKeySequence(QKeyCombination(combo_mods & ~Qt::ShiftModifier, qt_key)));
    }
    return std::nullopt;
}

// Letra ou apagar num campo de texto: o valor só vale depois, por Enter ou ao sair do campo.
bool IsTypingText(const QKeyEvent& event) {
    const QWidget* focus = QApplication::focusWidget();
    const bool text_field = focus && (focus->inherits("QLineEdit") || focus->inherits("QTextEdit") ||
                                      focus->inherits("QPlainTextEdit"));
    if (!text_field || (event.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        return false;
    }
    const int key = event.key();
    return key == Qt::Key_Backspace || key == Qt::Key_Delete || (!event.text().isEmpty() && event.text()[0].isPrint());
}

// Desfazer, colar e apagar são das referências (o quadro e as soltas) enquanto o teclado está nelas.
bool ReferencesOwnKey(const QKeyEvent& event) {
    const QWidget* focus = QApplication::focusWidget();
    return focus && focus->property(kReferenceKeysProperty).toBool() && OwnsReferenceKey(event);
}

bool SelectToolShortcut(StartMain* window, ToolId tool) {
    auto* panel = window->GetToolPanelWidget();
    if (!panel) {
        return false;
    }
    // Ferramenta Linework so com camada Linework ativa (SetLayerMode decide a faixa visivel).
    if (IsLineworkTool(tool) && !panel->IsVectorMode()) {
        return false;
    }
    panel->SelectTool(tool);
    return true;
}

bool DispatchPaintingShortcut(StartMain* window, ShortcutAction action) {
    if (action == ShortcutAction::ToggleEraser) {
        auto* panel = window->GetToolPanelWidget();
        if (!panel) {
            return false;
        }
        panel->ToggleEraser();
        return true;
    }
    auto* wheel = window->GetColorWheelWidget();
    if (!wheel) {
        return false;
    }
    if (action == ShortcutAction::SwapColors) {
        wheel->SwapColors();
        return true;
    }
    if (const auto step = ColorStepOfShortcutAction(action)) {
        wheel->StepColor(step->hue_deg, step->saturation, step->value);   // F43e
        return true;
    }
    wheel->ToggleTransparent();
    return true;
}

// Setas: so consome a tecla quando algo se moveu de fato (transformacao, Mover ou selecao). Um
// controle deslizante com foco segue recebendo as setas, como sempre.
bool DispatchNudgeShortcut(StartMain* window, NudgeDelta delta) {
    auto* canvas = window->GetCanvasWidget();
    if (!canvas) {
        return false;
    }
    const QWidget* focus = QApplication::focusWidget();
    if (focus && focus->inherits("QAbstractSlider")) {
        return false;
    }
    return CanvasKeyHandler::Nudge(*canvas, delta.dx, delta.dy);
}

bool DispatchBrushShortcut(StartMain* window, ShortcutAction action) {
    auto* canvas = window->GetCanvasWidget();
    if (!canvas) {
        return false;
    }
    if (const auto density = DensityOfShortcutAction(action)) {
        CanvasKeyHandler::SetBrushDensity(*canvas, *density);
        return true;
    }
    switch (action) {
        case ShortcutAction::BrushSizeDown:
        case ShortcutAction::BrushSizeUp:
            CanvasKeyHandler::StepBrushSize(*canvas, action == ShortcutAction::BrushSizeUp);
            return true;
        case ShortcutAction::BrushDensityDown:
        case ShortcutAction::BrushDensityUp:
            CanvasKeyHandler::StepBrushDensity(*canvas, action == ShortcutAction::BrushDensityUp);
            return true;
        case ShortcutAction::BrushHardnessDown:
        case ShortcutAction::BrushHardnessUp:
            CanvasKeyHandler::StepBrushHardness(*canvas, action == ShortcutAction::BrushHardnessUp);
            return true;
        default:
            return false;
    }
}

[[nodiscard]] bool IsBrushShortcut(ShortcutAction action) noexcept {
    const auto value = static_cast<int>(action);
    return value >= static_cast<int>(ShortcutAction::BrushSizeDown) &&
           value <= static_cast<int>(ShortcutAction::BrushDensity100);
}

// Acoes que o KeymapManager executa. As de documento sao o fallback de sempre para quando a QAction
// do menu nao recebe o atalho (ex.: barra de menus escondida); as demais acoes de menu ficam so na
// QAction, como antes da F12.
bool DispatchShortcutAction(StartMain* window, ShortcutAction action) {
    if (const auto tool = ToolOfShortcutAction(action)) {
        return SelectToolShortcut(window, *tool);
    }
    if (const auto nudge = NudgeOfShortcutAction(action)) {
        return DispatchNudgeShortcut(window, *nudge);
    }
    if (const auto favorite = FavoriteOfShortcutAction(action)) {
        auto* panel = window->GetToolPanelWidget();
        return panel && panel->GetToolStrip()->SelectFavoriteAt(*favorite);
    }
    if (IsBrushShortcut(action)) {
        return DispatchBrushShortcut(window, action);
    }
    switch (action) {
        case ShortcutAction::ToggleEraser:
        case ShortcutAction::SwapColors:
        case ShortcutAction::ToggleTransparent:
        case ShortcutAction::ColorHueDown:
        case ShortcutAction::ColorHueUp:
        case ShortcutAction::ColorSaturationDown:
        case ShortcutAction::ColorSaturationUp:
        case ShortcutAction::ColorValueDown:
        case ShortcutAction::ColorValueUp:
            return DispatchPaintingShortcut(window, action);
        case ShortcutAction::ToggleGuide:
            if (auto* canvas = window->GetCanvasWidget()) {
                CanvasGuideHandler::Toggle(*canvas);
            }
            return true;
        case ShortcutAction::ToggleSymmetry:
            if (auto* canvas = window->GetCanvasWidget()) {
                CanvasSymmetryHandler::Toggle(*canvas);
            }
            return true;
        case ShortcutAction::ViewPerfMonitor:
            if (auto* canvas = window->GetCanvasWidget()) {
                const auto keys = window->Shortcuts().ActiveSequences(action);
                canvas->PerfMonitor().SetCloseKey(
                    keys.isEmpty() ? QString() : keys.front().toString(QKeySequence::NativeText));
                canvas->PerfMonitor().ToggleOverlay();
                canvas->update();
            }
            return true;
        case ShortcutAction::ViewClassicInterface:
            return Zones::ReturnToClassic(*window);
        case ShortcutAction::FileNew:
            window->OnNewFile();
            return true;
        case ShortcutAction::FileOpen:
            window->OnOpenFile();
            return true;
        case ShortcutAction::FileSave:
            window->OnSaveFile();
            return true;
        case ShortcutAction::FileSaveAs:
            window->OnSaveFileAs();
            return true;
        case ShortcutAction::FileExport:
            window->OnExportImage();
            return true;
        case ShortcutAction::FileCloseTab:
            window->OnCloseActiveTab();
            return true;
        default:
            return false;
    }
}

} // namespace

// Acoes de menu (Desfazer, Copiar, Zoom, Camadas...) sao disparadas pela QAction ligada ao
// registry: a janela flutuante nao herda o atalho de janela da StartMain, mas o KeymapManager
// ouve o aplicativo inteiro.
bool KeymapManager::TriggerAction(ShortcutAction action) {
    if (DispatchShortcutAction(window_, action)) {
        return true;
    }
    QAction* qaction = window_->shortcut_binder_.Find(action);
    if (!qaction || !qaction->isEnabled()) {
        return false;
    }
    qaction->trigger();
    return true;
}

KeymapManager::KeymapManager(StartMain* window, QObject* parent)
    : QObject(parent), window_(window) {
    if (qApp) {
        qApp->installEventFilter(this);
    } else if (window_) {
        window_->installEventFilter(this);
    }
}

bool KeymapManager::eventFilter(QObject* watched, QEvent* event) {
    if (!window_) {
        return QObject::eventFilter(watched, event);
    }

    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) {
        return QObject::eventFilter(watched, event);
    }

    if (ShouldBypassGlobalShortcuts(window_, watched)) {
        return false;
    }

    auto* key_event = static_cast<QKeyEvent*>(event);
    const int key = key_event->key();

    // Modificadores puros (Ctrl, Shift) no Canvas: deixa CanvasKeyHandler gerenciar cursores
    if (watched == window_->GetCanvasWidget() &&
        (key == Qt::Key_Control || key == Qt::Key_Shift)) {
        return false;
    }

    // Atalho global da tecla Espaço (ativa pan mesmo com foco em outro painel sem recursão)
    if (key == Qt::Key_Space && window_->GetCanvasWidget()) {
        if (event->type() == QEvent::KeyPress) {
            if (!window_->GetCanvasWidget()->hasFocus()) {
                window_->GetCanvasWidget()->setFocus(Qt::ShortcutFocusReason);
            }
            CanvasKeyHandler::HandleKeyPress(*window_->GetCanvasWidget(), key_event);
        } else {
            CanvasKeyHandler::HandleKeyRelease(*window_->GetCanvasWidget(), key_event);
        }
        return true;
    }

    if (ReferencesOwnKey(*key_event)) {
        return false;
    }

    if (event->type() == QEvent::KeyPress && HandleKeyPress(key_event)) {
        return true;
    }

    return QObject::eventFilter(watched, event);
}

bool KeymapManager::Trigger(const QString& action_key) {
    const std::string key = action_key.toStdString();
    const auto action = ShortcutActionFromKey(key);
    if (!action || !window_) {
        return false;
    }
    return TriggerAction(*action);
}

bool KeymapManager::KeyLeavesDocumentAlone(const QWidget& canvas, const QKeyEvent& event) {
    const StartMain* window = FloatingCanvasHost::OwnerOf(&canvas);
    if (!window) {
        return false;
    }
    if (ShouldBypassGlobalShortcuts(window, nullptr)) {
        return IsTypingText(event);
    }
    const auto action = FindShortcutAction(window->Shortcuts(), event.modifiers(), event.key());
    return action && LeavesDocumentAlone(*action);
}

bool KeymapManager::ItemLeavesDocumentAlone(const QWidget& canvas, const QAction* item) {
    const StartMain* window = FloatingCanvasHost::OwnerOf(&canvas);
    const auto action = window ? window->shortcut_binder_.ActionOf(item) : std::nullopt;
    return action && LeavesDocumentAlone(*action);
}

bool KeymapManager::HandleKeyPress(QKeyEvent* event) {
    const auto mods = event->modifiers();
    const int key = event->key();

    // F10: TAB alterna a HUD. Consumido aqui, ANTES da navegacao de foco padrao do Qt.
    // Shift+Tab continua sendo foco reverso; Ctrl/Alt/Meta tambem nao alternam.
    // A guarda ShouldBypassGlobalShortcuts (eventFilter) ja impede o disparo em QLineEdit,
    // dialogo modal ou janela inativa. TAB fica reservado e nao entra na tabela editavel (F12).
    if (key == Qt::Key_Tab && !(mods & (Qt::ControlModifier | Qt::AltModifier |
                                        Qt::ShiftModifier | Qt::MetaModifier))) {
        window_->ToggleImmersiveMode();
        return true;
    }

    // F12: ferramentas, pintura e o fallback de documento vem do ShortcutRegistry (3 por acao).
    // As acoes de menu tambem passam por aqui para valer com o canvas flutuante em foco.
    const auto action = FindShortcutAction(window_->Shortcuts(), mods, key);
    if (!action) {
        return false;
    }
    return TriggerAction(*action);
}

} // namespace Draw
