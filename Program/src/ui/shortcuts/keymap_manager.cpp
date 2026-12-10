#include "keymap_manager.hpp"
#include "../canvas/canvas_key_handler.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "shortcut_registry.hpp"
#include "../tool_panels/tool_palette.hpp"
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
    return std::nullopt;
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
    wheel->ToggleTransparent();
    return true;
}

// Acoes que o KeymapManager executa. As de documento sao o fallback de sempre para quando a QAction
// do menu nao recebe o atalho (ex.: barra de menus escondida); as demais acoes de menu ficam so na
// QAction, como antes da F12.
bool DispatchShortcutAction(StartMain* window, ShortcutAction action) {
    if (const auto tool = ToolOfShortcutAction(action)) {
        return SelectToolShortcut(window, *tool);
    }
    switch (action) {
        case ShortcutAction::ToggleEraser:
        case ShortcutAction::SwapColors:
        case ShortcutAction::ToggleTransparent:
            return DispatchPaintingShortcut(window, action);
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

    if (event->type() == QEvent::KeyPress && HandleKeyPress(key_event)) {
        return true;
    }

    return QObject::eventFilter(watched, event);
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
    const auto action = FindShortcutAction(window_->Shortcuts(), mods, key);
    if (!action) {
        return false;
    }
    return DispatchShortcutAction(window_, *action);
}

} // namespace Draw
