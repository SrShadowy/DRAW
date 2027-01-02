// F12 — atalhos personalizados na StartMain real: o teclado (KeymapManager) e os menus seguem o
// registry; 3 combinacoes por acao; persistencia entre aberturas; e a pagina Preferencias -> Atalhos
// (conflito recusado nomeando o ocupante, TAB nao capturavel, busca, restaurar padroes).
// O nivel puro (tabela + apendice do settings.bin) fica em test_shortcut_registry.cpp.
#include "../src/brush/brush_manager.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/shortcuts/shortcut_registry.hpp"
#include "../src/ui/preferences/shortcuts_preferences_page.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/color/color_sliders_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QMouseEvent>
#include <cmath>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
// A captura do QKeySequenceEdit é síncrona (acontece no próprio envio da tecla, medido: 0 ms) e o
// teste encerra a edição ele mesmo (editingFinished), sem o timer interno. A folga só pesa quando
// nada é capturado de propósito (tecla recusada): 50 ms bastam.
constexpr int kCaptureTimeoutMs = 50;

QKeySequence Seq(const char* text) {
    return QKeySequence::fromString(QString::fromLatin1(text), QKeySequence::PortableText);
}

void SendKey(QWidget& target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, key, mods);
    QApplication::sendEvent(&target, &press);
    QKeyEvent release(QEvent::KeyRelease, key, mods);
    QApplication::sendEvent(&target, &release);
    QApplication::processEvents();
}

void ShowWindow(StartMain& window) {
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
}

ToolId CurrentTool(StartMain& window) {
    return window.GetToolPanelWidget()->CurrentToolId();
}

QList<QKeySequence> MenuShortcuts(StartMain& window, const char* object_name) {
    auto* action = window.findChild<QAction*>(object_name);
    assert(action);
    return action->shortcuts();
}

QToolButton* StripButton(StartMain& window, const QString& description) {
    auto* strip = window.GetToolPanelWidget()->GetToolStrip();
    assert(strip);
    for (QToolButton* button : strip->findChildren<QToolButton*>()) {
        if (button->toolTip().contains(description)) {
            return button;
        }
    }
    return nullptr;
}

void ApplyRegistry(StartMain& window, const ShortcutRegistry& registry) {
    UserSettings settings = window.SettingsStore().Settings();
    settings.shortcut_overrides = registry.ToOverrides();
    window.SettingsStore().SetSettings(settings);
    QApplication::processEvents();
}

// Teste 1 — sem configuracao: as teclas de antes continuam valendo e os menus exibem o mesmo.
void TestDefaultsOnRealWindow() {
    std::cout << "[1] padroes: teclado e menus iguais a antes da F12..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    QWidget& canvas = *window.GetCanvasWidget();

    SendKey(canvas, Qt::Key_B);
    assert(CurrentTool(window) == ToolId::Brush);
    SendKey(canvas, Qt::Key_P);
    assert(CurrentTool(window) == ToolId::Pen);
    SendKey(canvas, Qt::Key_L);
    assert(CurrentTool(window) == ToolId::SelectLasso);
    // Compat: tecla unica com Shift segurado ainda troca de ferramenta.
    SendKey(canvas, Qt::Key_B, Qt::ShiftModifier);
    assert(CurrentTool(window) == ToolId::Brush);

    assert(MenuShortcuts(window, "actionSalvar") == QList<QKeySequence>{Seq("Ctrl+S")});
    assert(MenuShortcuts(window, "actionRefazer") ==
           (QList<QKeySequence>{Seq("Ctrl+Y"), Seq("Ctrl+Shift+Z")}));
    assert(MenuShortcuts(window, "actionEspelharHorizontal") == QList<QKeySequence>{Seq("H")});
    assert(MenuShortcuts(window, "actionPreferencias") == QList<QKeySequence>{Seq("Ctrl+,")});
    assert(MenuShortcuts(window, "actionGirar90Horario").isEmpty());
}

// Teste 2 — 3 combinacoes disparam a mesma acao; tirar uma nao afeta as outras; menus acompanham.
void TestThreeBindsOnRealWindow() {
    std::cout << "[2] tres combinacoes na janela real; menu segue o registry..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    QWidget& canvas = *window.GetCanvasWidget();

    ShortcutRegistry registry = window.Shortcuts();
    assert(registry.Assign(ShortcutAction::ToolPen, 1, Seq("F1")).Ok());
    assert(registry.Assign(ShortcutAction::ToolPen, 2, Seq("Ctrl+1")).Ok());
    assert(registry.Assign(ShortcutAction::FileSave, 0, Seq("Ctrl+Alt+S")).Ok());
    ApplyRegistry(window, registry);
    assert(window.Shortcuts() == registry);

    const std::pair<int, Qt::KeyboardModifiers> pen_keys[] = {
        {Qt::Key_P, Qt::NoModifier}, {Qt::Key_F1, Qt::NoModifier}, {Qt::Key_1, Qt::ControlModifier}};
    for (const auto& [key, mods] : pen_keys) {
        SendKey(canvas, Qt::Key_B);
        assert(CurrentTool(window) == ToolId::Brush);
        SendKey(canvas, key, mods);
        assert(CurrentTool(window) == ToolId::Pen);
    }
    assert(MenuShortcuts(window, "actionSalvar") == QList<QKeySequence>{Seq("Ctrl+Alt+S")});

    registry.Clear(ShortcutAction::ToolPen, 1);
    ApplyRegistry(window, registry);
    SendKey(canvas, Qt::Key_B);
    SendKey(canvas, Qt::Key_F1);
    assert(CurrentTool(window) == ToolId::Brush);   // F1 saiu
    SendKey(canvas, Qt::Key_1, Qt::ControlModifier);
    assert(CurrentTool(window) == ToolId::Pen);     // Ctrl+1 continua
    SendKey(canvas, Qt::Key_B);
    SendKey(canvas, Qt::Key_P);
    assert(CurrentTool(window) == ToolId::Pen);     // P continua
}

// Teste 2b — F34: a tecla de "Pincel favorito N" escolhe o favorito daquela posição da barra.
void TestFavoriteByPositionOnRealWindow() {
    std::cout << "[2b] pincel favorito N pelo teclado, na janela real..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    QWidget& canvas = *window.GetCanvasWidget();
    auto* panel = window.GetToolPanelWidget();
    const auto active = [&panel]() {
        const BrushPreset* preset =
            BrushManager::Instance().GetPreset(static_cast<size_t>(panel->BrushPalette().ActivePresetIdx()));
        return preset ? QString::fromStdString(preset->id) : QString();
    };
    const QString oil = QStringLiteral("builtin_oil");
    const QString other = QStringLiteral("builtin_marker");
    panel->GetToolStrip()->SetFavorites({other, oil});
    ShortcutRegistry registry = window.Shortcuts();
    assert(registry.Assign(ShortcutAction::Favorite1, 0, Seq("Ctrl+1")).Ok());
    assert(registry.Assign(ShortcutAction::Favorite2, 0, Seq("Ctrl+2")).Ok());
    assert(registry.Assign(ShortcutAction::Favorite3, 0, Seq("Ctrl+3")).Ok());
    ApplyRegistry(window, registry);

    SendKey(canvas, Qt::Key_2, Qt::ControlModifier);
    assert(active() == oil);
    SendKey(canvas, Qt::Key_1, Qt::ControlModifier);
    assert(active() == other);
    SendKey(canvas, Qt::Key_3, Qt::ControlModifier);   // não há terceiro favorito: nada muda
    assert(active() == other);
    panel->GetToolStrip()->SetFavorites({oil, other});   // trocou a ordem: a tecla segue a posição
    SendKey(canvas, Qt::Key_1, Qt::ControlModifier);
    assert(active() == oil);
    window.SettingsStore().ResetToDefaults();
}

// Teste 3 — fechar e reabrir preserva os binds; "Restaurar padrões" volta exatamente aos de fabrica.
void TestPersistAcrossRestart() {
    std::cout << "[3] binds sobrevivem ao reinicio; restaurar volta aos padroes..." << std::endl;
    ShortcutRegistry expected;
    assert(expected.Assign(ShortcutAction::ToolAirbrush, 0, Seq("F2")).Ok());
    assert(expected.Assign(ShortcutAction::ToolAirbrush, 1, Seq("Shift+F2")).Ok());
    assert(expected.Assign(ShortcutAction::ToolAirbrush, 2, Seq("Ctrl+F2")).Ok());
    expected.Clear(ShortcutAction::ToolSelectLasso, 0);
    assert(expected.Assign(ShortcutAction::ToolPen, 1, Seq("S")).Ok());
    {
        StartMain window;
        window.SettingsStore().ResetToDefaults();
        ApplyRegistry(window, expected);
    }
    StartMain window;
    ShowWindow(window);
    assert(window.Shortcuts() == expected);
    QWidget& canvas = *window.GetCanvasWidget();
    SendKey(canvas, Qt::Key_F2, Qt::ControlModifier);
    assert(CurrentTool(window) == ToolId::Airbrush);
    SendKey(canvas, Qt::Key_S);
    assert(CurrentTool(window) == ToolId::Pen);

    window.SettingsStore().ResetToDefaults();
    QApplication::processEvents();
    assert(window.Shortcuts() == ShortcutRegistry());
    assert(window.SettingsStore().Settings().shortcut_overrides.empty());
    SendKey(canvas, Qt::Key_S);
    assert(CurrentTool(window) == ToolId::SelectLasso);
}

bool WaitForCapture(QKeySequenceEdit& editor, const QKeySequence& before) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < kCaptureTimeoutMs) {
        QApplication::processEvents();
        if (!editor.hasFocus() || editor.keySequence() != before) {
            return true;
        }
    }
    return false;
}

void TypeInto(QKeySequenceEdit& editor, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    editor.setFocus();
    QApplication::processEvents();
    // O "antes" é lido ANTES da tecla: lido depois, a condição "mudou" nunca valia e cada digitação
    // esperava o timeout inteiro. Sem captura (o TAB, de propósito) a espera vai até o fim; quem
    // confere o resultado são as verificações do próprio teste.
    const QKeySequence before = editor.keySequence();
    SendKey(editor, key, mods);
    WaitForCapture(editor, before);
    // Encerra a captura como o usuario faria ao sair do campo.
    QMetaObject::invokeMethod(&editor, "editingFinished", Qt::DirectConnection);
    QApplication::processEvents();
}

// Teste 4 — a pagina: conflito recusado nomeando o ocupante, captura real, TAB, limpar, busca.
void TestPreferencesPage() {
    std::cout << "[4] pagina de atalhos: conflito, captura, TAB, limpar, busca, padroes..." << std::endl;
    ShortcutsPreferencesPage page{ShortcutRegistry()};
    page.resize(kTestWindowWidth, kTestWindowHeight);
    page.show();
    page.activateWindow();
    QApplication::processEvents();

    QStringList refusals;
    QObject::connect(&page, &ShortcutsPreferencesPage::assignmentRefused,
                     [&refusals](const QString& message) { refusals << message; });

    const auto result = page.TryAssign(ShortcutAction::ToolPen, 0, Seq("B"));
    assert(result.status == ShortcutAssignStatus::Conflict);
    assert(refusals.size() == 1 && refusals.back().contains("Pincel"));
    assert(page.Edited().Binds(ShortcutAction::ToolPen)[0] == Seq("P"));
    assert(page.EditorFor(ShortcutAction::ToolPen, 0)->keySequence() == Seq("P"));

    // Captura de verdade no campo 2 da Caneta: F7 entra, B (do Pincel) e recusado.
    QKeySequenceEdit& slot2 = *page.EditorFor(ShortcutAction::ToolPen, 1);
    TypeInto(slot2, Qt::Key_F7);
    assert(page.Edited().Binds(ShortcutAction::ToolPen)[1] == Seq("F7"));
    TypeInto(slot2, Qt::Key_B);
    assert(page.Edited().Binds(ShortcutAction::ToolPen)[1] == Seq("F7"));
    assert(slot2.keySequence() == Seq("F7"));
    assert(refusals.size() == 2 && refusals.back().contains("Pincel"));

    // TAB nunca vira atalho (o campo ou passa o foco adiante, ou a atribuicao e recusada).
    const ShortcutRegistry before_tab = page.Edited();
    TypeInto(*page.EditorFor(ShortcutAction::ToolPen, 2), Qt::Key_Tab);
    assert(page.Edited() == before_tab);
    assert(!page.Edited().Find(QKeySequence(Qt::Key_Tab)).has_value());

    // AltGr (ou Super) sozinho não vira um símbolo desconhecido: o campo ignora, o registro recusa.
    const ShortcutRegistry before_altgr = page.Edited();
    TypeInto(*page.EditorFor(ShortcutAction::ToolPen, 2), Qt::Key_AltGr);
    assert(page.Edited() == before_altgr);
    assert(page.EditorFor(ShortcutAction::ToolPen, 2)->keySequence().isEmpty());
    assert(page.TryAssign(ShortcutAction::ToolPen, 2, QKeySequence(Qt::Key_AltGr)).status ==
           ShortcutAssignStatus::InvalidSequence);
    assert(page.TryAssign(ShortcutAction::ToolPen, 2, QKeySequence(Qt::Key_Super_L)).status ==
           ShortcutAssignStatus::InvalidSequence);

    // F34f: a tecla de um pincel também é recusada, nomeando o pincel.
    BrushPreset owner;
    owner.id = "user_shortcut_owner";
    owner.name = "Dono da Tecla";
    owner.toolbar_shortcut = "Ctrl+Alt+4";
    const size_t owner_index = BrushManager::Instance().AddPreset(owner);
    const ShortcutRegistry before_brush = page.Edited();
    assert(page.TryAssign(ShortcutAction::ToolPen, 2, Seq("Ctrl+Alt+4")).status ==
           ShortcutAssignStatus::UsedByBrush);
    assert(page.Edited() == before_brush && refusals.back().contains("Dono da Tecla"));
    assert(BrushManager::Instance().RemovePreset(owner_index));
    assert(page.TryAssign(ShortcutAction::ToolPen, 2, Seq("Ctrl+Alt+4")).Ok());
    page.TryAssign(ShortcutAction::ToolPen, 2, QKeySequence());
    refusals.clear();

    // Limpar um campo nao afeta os outros dois.
    slot2.clear();
    QApplication::processEvents();
    assert(page.Edited().Binds(ShortcutAction::ToolPen)[1].isEmpty());
    assert(page.Edited().Binds(ShortcutAction::ToolPen)[0] == Seq("P"));

    page.ApplyFilter(QString::fromUtf8("laço"));
    assert(page.IsRowVisible(ShortcutAction::ToolSelectLasso));
    assert(!page.IsRowVisible(ShortcutAction::ToolPen));
    page.ApplyFilter("Ctrl+Shift+S");
    assert(page.IsRowVisible(ShortcutAction::FileSaveAs));
    assert(!page.IsRowVisible(ShortcutAction::FileSave));
    page.ApplyFilter(QString());
    assert(page.IsRowVisible(ShortcutAction::ToolPen));

    assert(page.TryAssign(ShortcutAction::ToolAirbrush, 0, Seq("F5")).Ok());
    QPushButton* reset = nullptr;
    for (QPushButton* button : page.findChildren<QPushButton*>()) {
        if (button->text().contains("padrão")) {
            reset = button;
        }
    }
    assert(reset);
    reset->click();
    assert(page.Edited() == ShortcutRegistry());
    assert(page.EditorFor(ShortcutAction::ToolAirbrush, 0)->keySequence().isEmpty());
}

// Teste 5 — o dialogo de Preferencias grava os atalhos so no OK; Cancelar descarta.
void TestPreferencesDialogAppliesOnOk() {
    std::cout << "[5] Preferencias: OK aplica os atalhos, Cancelar descarta..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);

    const auto run_dialog = [&window](const char* key, bool accept) {
        bool saw_page = false;
        QTimer::singleShot(30, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) {
                return;
            }
            auto* page = dialog->findChild<ShortcutsPreferencesPage*>();
            saw_page = page != nullptr;
            if (page) {
                page->TryAssign(ShortcutAction::ToolAirbrush, 0, Seq(key));
            }
            accept ? dialog->accept() : dialog->reject();
        });
        PreferencesDialog::Show(window);
        assert(saw_page);
    };

    run_dialog("F5", false);
    assert(!window.Shortcuts().Find(Seq("F5")).has_value());
    run_dialog("F4", true);
    const auto found = window.Shortcuts().Find(Seq("F4"));
    assert(found == ShortcutAction::ToolAirbrush);
    assert(window.SettingsStore().Settings().shortcut_overrides.size() == 1);
    // O offscreen nao devolve a ativacao a janela principal quando o modal fecha; sem janela
    // ativa a guarda ShouldBypassGlobalShortcuts (correta) ignora o teclado.
    window.activateWindow();
    QApplication::processEvents();
    SendKey(*window.GetCanvasWidget(), Qt::Key_F4);
    assert(CurrentTool(window) == ToolId::Airbrush);
    window.SettingsStore().ResetToDefaults();
}

void DrawStroke(CanvasWidget& canvas, std::initializer_list<Vec2> path) {
    const Vec2 center(canvas.width() * 0.5, canvas.height() * 0.5);
    QEvent::Type type = QEvent::MouseButtonPress;
    Qt::MouseButtons buttons = Qt::LeftButton;
    size_t i = 0;
    for (const Vec2& c : path) {
        if (i + 1 == path.size()) {
            type = QEvent::MouseButtonRelease;
            buttons = Qt::NoButton;
        } else if (i > 0) {
            type = QEvent::MouseMove;
        }
        const Vec2 s = canvas.CanvasToScreen(c, center);
        const QPointF p(s.x, s.y);
        QMouseEvent ev(type, p, p, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
        ++i;
    }
    QApplication::processEvents();
}

uint64_t HashTranslated(const Canvas& source, int dx) {
    Canvas reference(source.Width(), source.Height(), 300.0);
    reference.ActiveLayer()->Grid() = source.ActiveLayer()->Grid().Translated(dx, 0);
    return TestHash::HashCanvasPixels(reference);
}

// Teste 6 — setas de ajuste fino (Mover, transformação e seleção), teclas de pincel no estilo
// Photoshop e a reta com Shift só onde há pincel (o pedido: Shift deixava rastro no transformar).
void TestNudgeBrushKeysAndShiftLine() {
    std::cout << "[6] setas, teclas de pincel e Shift-linha so com pincel..." << std::endl;
    constexpr double kEps = 1e-9;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    CanvasWidget& canvas = *window.GetCanvasWidget();
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    Canvas& doc = *canvas.GetCanvas();

    panel.SelectTool(ToolId::Pen);
    DrawStroke(canvas, {Vec2(120, 120), Vec2(160, 140), Vec2(200, 150)});
    assert(doc.ActiveLayer()->Grid().ActiveTileCount() > 0);
    assert(CanvasStrokeHandler::StraightLineShiftAvailable(canvas));

    // Segurando Shift e movendo sem clicar: a repintura cobre a linha-guia inteira (do último ponto
    // ao cursor), não só o anel do cursor. Antes ficavam pedaços dela na tela como rastro.
    {
        const Vec2 center(canvas.width() * 0.5, canvas.height() * 0.5);
        // Como no sistema: o aperto do Shift traz o estado de antes (o Qt 6 inverte o bit dele).
        QKeyEvent shift_down(QEvent::KeyPress, Qt::Key_Shift, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &shift_down);
        assert(canvas.ModifierHeld(ModifierFunction::StraightLine));
        const Vec2 anchor = canvas.CanvasToScreen(Vec2(200, 150), center);
        constexpr double kHoverOffsetPx = 60.0;
        for (const Vec2 s : {Vec2(anchor.x + kHoverOffsetPx, anchor.y + kHoverOffsetPx),
                             Vec2(anchor.x - kHoverOffsetPx, anchor.y + kHoverOffsetPx)}) {
            QMouseEvent hover(QEvent::MouseMove, QPointF(s.x, s.y), QPointF(s.x, s.y), Qt::NoButton,
                              Qt::NoButton, Qt::ShiftModifier);
            QApplication::sendEvent(&canvas, &hover);
            const QRect guide = canvas.StraightGuideRepaintRect();
            assert(guide.contains(QPoint(static_cast<int>(s.x), static_cast<int>(s.y))));
            assert(guide.contains(QPoint(static_cast<int>(anchor.x), static_cast<int>(anchor.y))));
        }
        QKeyEvent shift_up(QEvent::KeyRelease, Qt::Key_Shift, Qt::ShiftModifier);
        QApplication::sendEvent(&canvas, &shift_up);
        assert(canvas.StraightGuideRepaintRect().isEmpty());
        assert(!canvas.ModifierHeld(ModifierFunction::StraightLine));
        QApplication::processEvents();
    }

    // Pincel: [ e ] seguem funcionando, agora pelo registry; números fixam a densidade.
    BrushEngine& engine = window.GetBrushEngine();
    const double size0 = engine.Params().size;
    SendKey(canvas, Qt::Key_BracketRight);
    assert(engine.Params().size > size0);
    const double size1 = engine.Params().size;
    SendKey(canvas, Qt::Key_BracketLeft);
    assert(engine.Params().size < size1);
    SendKey(canvas, Qt::Key_5);
    assert(std::abs(engine.Params().density - 0.5) < kEps);
    assert(std::abs(panel.CurrentParams().density - 0.5) < kEps);   // o painel acompanha
    SendKey(canvas, Qt::Key_0);
    assert(std::abs(engine.Params().density - 1.0) < kEps);
    // Os parâmetros do pincel persistem entre execuções: parte de um valor conhecido, senão rodadas
    // seguidas levam a dureza a 0 e o passo para baixo não tem para onde ir.
    constexpr double kHardnessStart = 0.5;
    constexpr double kHardnessStep = 0.1;   // passo de CanvasKeyHandler::StepBrushHardness
    BrushParams start = engine.Params();
    start.hardness = kHardnessStart;
    engine.SetParams(start);
    SendKey(canvas, Qt::Key_BraceLeft, Qt::ShiftModifier);
    assert(std::abs(engine.Params().hardness - (kHardnessStart - kHardnessStep)) < kEps);
    SendKey(canvas, Qt::Key_BraceRight, Qt::ShiftModifier);
    assert(std::abs(engine.Params().hardness - kHardnessStart) < kEps);

    // Com pincel ativo, seta não mexe em nada.
    const uint64_t painted = TestHash::HashCanvasPixels(doc);
    SendKey(canvas, Qt::Key_Right);
    assert(TestHash::HashCanvasPixels(doc) == painted);

    // Mover: 1 px, Shift = 10 px; toques seguidos são um passo de desfazer só (F36a).
    panel.SelectTool(ToolId::Move);
    assert(!CanvasStrokeHandler::StraightLineShiftAvailable(canvas));
    const uint64_t expected = HashTranslated(doc, 11);
    SendKey(canvas, Qt::Key_Right);
    SendKey(canvas, Qt::Key_Right, Qt::ShiftModifier);
    assert(TestHash::HashCanvasPixels(doc) == expected);
    canvas.Undo();
    assert(TestHash::HashCanvasPixels(doc) == painted);

    // Transformação: a seta desloca o quadro e o Shift não oferece a reta (era o rastro).
    panel.SelectTool(ToolId::Pen);
    canvas.StartTransform();
    assert(canvas.IsTransformActive());
    assert(!CanvasStrokeHandler::StraightLineShiftAvailable(canvas));
    const QRectF box0 = canvas.TransformBoundingBox();
    SendKey(canvas, Qt::Key_Left);
    SendKey(canvas, Qt::Key_Up, Qt::ShiftModifier);
    const QRectF box1 = canvas.TransformBoundingBox();
    assert(std::abs(box1.left() - (box0.left() - kNudgeStepPx)) < kEps);
    assert(std::abs(box1.top() - (box0.top() - kNudgeLargeStepPx)) < kEps);
    assert(std::abs(box1.width() - box0.width()) < kEps);
    canvas.CancelTransform();
    assert(TestHash::HashCanvasPixels(doc) == painted);

    // Seleção: a seta move o contorno (não os pixels) e desfaz em um passo.
    canvas.SelectAll();
    panel.SelectTool(ToolId::SelectRect);
    const RectI sel0 = doc.GetSelection().Bounds();
    SendKey(canvas, Qt::Key_Down);
    assert(doc.GetSelection().Bounds().y0 == sel0.y0 + kNudgeStepPx);
    assert(TestHash::HashCanvasPixels(doc) == painted);
    const size_t selection_steps = canvas.History().UndoSteps();
    SendKey(canvas, Qt::Key_Down);
    SendKey(canvas, Qt::Key_Right, Qt::ShiftModifier);
    assert(canvas.History().UndoSteps() == selection_steps);   // continua o mesmo passo
    assert(doc.GetSelection().Bounds().x0 == sel0.x0 + kNudgeLargeStepPx);
    canvas.Undo();
    assert(doc.GetSelection().Bounds().y0 == sel0.y0 && doc.GetSelection().Bounds().x0 == sel0.x0);
    SendKey(canvas, Qt::Key_Down);
    SendKey(canvas, Qt::Key_Up);   // voltou ao começo: não sobra passo nenhum
    assert(canvas.History().UndoSteps() == selection_steps - 1);
    window.SettingsStore().ResetToDefaults();
}

// F43e — cor pelo teclado: as ações Color* não têm tecla de fábrica; com uma tecla atribuída,
// andam a cor ativa em matiz, saturação e brilho, e a roda, os sliders e o pincel acompanham.
void TestColorStepShortcuts() {
    std::cout << "[7] cor pelo teclado: matiz, saturacao e brilho por atalho editavel..." << std::endl;
    assert(ShortcutRegistry().ActiveSequences(ShortcutAction::ColorHueUp).isEmpty());   // sem tecla de fábrica
    const auto step = ColorStepOfShortcutAction(ShortcutAction::ColorSaturationDown);
    assert(step && step->hue_deg == 0 && step->saturation < 0 && step->value == 0);
    assert(!ColorStepOfShortcutAction(ShortcutAction::SwapColors));

    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    QWidget& canvas = *window.GetCanvasWidget();
    ShortcutRegistry registry = window.Shortcuts();
    assert(registry.Assign(ShortcutAction::ColorHueUp, 0, Seq("F6")).Ok());
    assert(registry.Assign(ShortcutAction::ColorHueDown, 0, Seq("F7")).Ok());
    assert(registry.Assign(ShortcutAction::ColorValueDown, 0, Seq("F8")).Ok());
    assert(registry.Assign(ShortcutAction::ColorSaturationDown, 0, Seq("F5")).Ok());
    ApplyRegistry(window, registry);

    ColorWheelWidget& wheel = *window.GetColorWheelWidget();
    const auto hsv = [&wheel]() {
        const Color32 c = wheel.CurrentColor();
        return QColor(c.r, c.g, c.b);
    };
    // A cor é guardada em 8 bits por canal: a matiz lida de volta vem com fração, arredonda-se.
    const auto hue = [&hsv]() { return static_cast<int>(std::lround(hsv().hsvHueF() * 360.0)); };
    wheel.SetColor(Color32(255, 0, 0, 255));              // vermelho puro: matiz 0, saturação e brilho 100%

    SendKey(canvas, Qt::Key_F6);
    assert(hue() == static_cast<int>(kColorKeyHueStepDeg));
    const auto* sliders = window.findChild<ColorSlidersWidget*>("colorSliders");
    assert(sliders && sliders->CurrentColor() == wheel.CurrentColor());   // os sliders acompanham
    SendKey(canvas, Qt::Key_F7);
    SendKey(canvas, Qt::Key_F7);                           // abaixo de 0 a matiz dá a volta
    assert(hue() == 360 - static_cast<int>(kColorKeyHueStepDeg));

    SendKey(canvas, Qt::Key_F8);
    assert(hsv().value() < 255 && hsv().value() > 230);    // brilho −5%
    for (int i = 0; i < 30; ++i) {
        SendKey(canvas, Qt::Key_F5);                       // saturação até o chão: não passa de 0
    }
    assert(hsv().hsvSaturation() == 0);
}

// F12 — as dicas das ferramentas fixas da faixa seguem o registry, não teclas gravadas no texto.
void TestStripTooltipsFollowRegistry() {
    std::cout << "[8] dicas da faixa seguem as teclas remapeadas..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);

    QToolButton* brush = StripButton(window, QStringLiteral("Pincel / Pintura"));
    QToolButton* pen = StripButton(window, QStringLiteral("Caneta / Tinta"));
    QToolButton* eraser = StripButton(window, QStringLiteral("Borracha"));
    QToolButton* selection = StripButton(window, QStringLiteral("Seleção"));
    QToolButton* airbrush = StripButton(window, QStringLiteral("Aerógrafo"));
    assert(brush && pen && eraser && selection && airbrush);
    assert(brush->toolTip().contains(QStringLiteral("[B]")));
    assert(pen->toolTip().contains(QStringLiteral("[P]")));
    assert(eraser->toolTip().contains(QStringLiteral("[E]")));   // ToggleEraser, não ToolEraser
    assert(selection->toolTip().contains(QStringLiteral("[M / S / L / W]")));
    assert(!airbrush->toolTip().contains(QStringLiteral("[")));   // sem tecla de fábrica

    ShortcutRegistry registry = window.Shortcuts();
    assert(registry.Assign(ShortcutAction::ToolBrush, 0, Seq("F5")).Ok());
    assert(registry.Assign(ShortcutAction::ToggleEraser, 0, Seq("F6")).Ok());
    ApplyRegistry(window, registry);
    assert(brush->toolTip().contains(QStringLiteral("[F5]")));
    assert(!brush->toolTip().contains(QStringLiteral("[B]")));
    assert(eraser->toolTip().contains(QStringLiteral("[F6]")));

    registry.Clear(ShortcutAction::ToolBrush, 0);
    assert(registry.Assign(ShortcutAction::ToolBrush, 0, Seq("B")).Ok());
    ApplyRegistry(window, registry);
    assert(brush->toolTip().contains(QStringLiteral("[B]")));
}

// F12 — o canvas nao tem mais lista propria: as teclas que eram fixas vem do registry, com as
// segundas teclas (Ctrl+=, Ctrl+_, Ctrl+0, Backspace, Alt+Backspace, F3/F9) iguais as de antes.
void TestCanvasShortcutsFromRegistry() {
    std::cout << "[9] teclas do canvas agora vem do registry (zoom, apagar, preencher, medidor)..."
              << std::endl;
    constexpr float kZoomProbe = 2.0f;
    constexpr float kZoomTolerance = 1e-6f;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    CanvasWidget& canvas = *window.GetCanvasWidget();
    Canvas& doc = *canvas.GetCanvas();

    SendKey(canvas, Qt::Key_A, Qt::ControlModifier);
    assert(doc.GetSelection().HasSelection());
    SendKey(canvas, Qt::Key_D, Qt::ControlModifier);
    assert(!doc.GetSelection().HasSelection());

    canvas.SetZoom(kZoomProbe);
    SendKey(canvas, Qt::Key_Equal, Qt::ControlModifier);
    assert(canvas.ViewportZoom() > kZoomProbe);
    canvas.SetZoom(kZoomProbe);
    SendKey(canvas, Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier);   // teclado comum
    assert(canvas.ViewportZoom() > kZoomProbe);
    canvas.SetZoom(kZoomProbe);
    SendKey(canvas, Qt::Key_Minus, Qt::ControlModifier);
    assert(canvas.ViewportZoom() < kZoomProbe);
    canvas.SetZoom(kZoomProbe);
    SendKey(canvas, Qt::Key_Underscore, Qt::ControlModifier | Qt::ShiftModifier);
    assert(canvas.ViewportZoom() < kZoomProbe);
    canvas.SetZoom(kZoomProbe);
    SendKey(canvas, Qt::Key_0, Qt::ControlModifier);
    assert(std::abs(canvas.ViewportZoom() - 1.0f) < kZoomTolerance);

    constexpr int kStrokeX = 160;
    constexpr int kStrokeY = 140;
    window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    DrawStroke(canvas, {Vec2(120, 120), Vec2(kStrokeX, kStrokeY), Vec2(200, 150)});
    assert(doc.ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY).a != 0);
    SendKey(canvas, Qt::Key_A, Qt::ControlModifier);
    SendKey(canvas, Qt::Key_Backspace);
    assert(doc.ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY).a == 0);
    const Color32 kFill(255, 0, 0, 255);
    window.GetBrushEngine().SetActiveColor(kFill);
    SendKey(canvas, Qt::Key_Backspace, Qt::AltModifier);
    assert(doc.ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY) == kFill);
    SendKey(canvas, Qt::Key_D, Qt::ControlModifier);

    assert(!canvas.PerfMonitor().IsOverlayVisible());
    SendKey(canvas, Qt::Key_F3);
    assert(canvas.PerfMonitor().IsOverlayVisible());
    SendKey(canvas, Qt::Key_F9);
    assert(!canvas.PerfMonitor().IsOverlayVisible());
    window.SettingsStore().ResetToDefaults();
}

// F12 — trocar a tecla do Desfazer tira o Ctrl+Z antigo do canvas e a nova tecla desfaz.
void TestRemappedUndoOnCanvas() {
    std::cout << "[10] trocar a tecla do Desfazer: Ctrl+Z nao faz mais nada, a nova desfaz..."
              << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    ShowWindow(window);
    constexpr int kStrokeX = 160;
    constexpr int kStrokeY = 140;
    CanvasWidget& canvas = *window.GetCanvasWidget();
    window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    DrawStroke(canvas, {Vec2(120, 120), Vec2(kStrokeX, kStrokeY), Vec2(200, 150)});
    const size_t steps = canvas.History().UndoSteps();
    assert(steps > 0);
    assert(canvas.GetCanvas()->ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY).a != 0);

    ShortcutRegistry registry = window.Shortcuts();
    assert(registry.Assign(ShortcutAction::EditUndo, 0, Seq("Ctrl+Alt+U")).Ok());
    ApplyRegistry(window, registry);

    SendKey(canvas, Qt::Key_Z, Qt::ControlModifier);
    assert(canvas.History().UndoSteps() == steps);   // Ctrl+Z antigo nao desfaz mais
    assert(canvas.GetCanvas()->ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY).a != 0);
    SendKey(canvas, Qt::Key_U, Qt::ControlModifier | Qt::AltModifier);
    assert(canvas.History().UndoSteps() == steps - 1);
    assert(canvas.GetCanvas()->ActiveLayer()->Grid().GetPixel(kStrokeX, kStrokeY).a == 0);
    window.SettingsStore().ResetToDefaults();
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    // A biblioteca de pincéis não segue o modo de teste do Qt: sem isto, o teste gravaria na real.
    QTemporaryDir brush_dir;
    assert(brush_dir.isValid());
    BrushManager::SetConfigDirectory(brush_dir.path().toStdString());
    QApplication app(argc, argv);

    TestDefaultsOnRealWindow();
    TestThreeBindsOnRealWindow();
    TestFavoriteByPositionOnRealWindow();
    TestPersistAcrossRestart();
    TestPreferencesPage();
    TestPreferencesDialogAppliesOnOk();
    TestNudgeBrushKeysAndShiftLine();
    TestColorStepShortcuts();
    TestStripTooltipsFollowRegistry();
    TestCanvasShortcutsFromRegistry();
    TestRemappedUndoOnCanvas();

    std::cout << "[PASS] ShortcutsUi: all 11 checks passed." << std::endl;
    return 0;
}
