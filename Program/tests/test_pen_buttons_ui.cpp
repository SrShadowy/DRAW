// F48 — teclas modificadoras e botões laterais da caneta configuráveis (pedido de usuário com Huion
// H430P: "não é possível remover a tecla SHIFT" e "não consegui configurar os botões da caneta").
// Aqui: a tabela pura (padrões, conflito, anexo do settings.bin), a página das Preferências e, na
// StartMain real, que o botão lateral nunca pinta e faz a ação escolhida, e que tirar o Shift da
// reta e pôr o Shift no conta-gotas vale no canvas.
#include "../src/io/state_crc32.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/input_preferences_page.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabletEvent>
#include <cassert>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr double kPenPressure = 0.8;

// Teste 1 — tabela pura: padrões válidos e iguais aos de antes, conflito por contexto, Espaço só
// na mão e o anexo do settings.bin (ida e volta; corrompido = padrão).
void TestModelAndChunk() {
    std::cout << "[1] tabela: padroes, conflito e anexo do settings.bin..." << std::endl;
    const InputSettings defaults;
    assert(IsValidInputSettings(defaults));
    assert(defaults.KeyOf(ModifierFunction::StraightLine) == ModifierKey::Shift);
    assert(defaults.KeyOf(ModifierFunction::TempEyedropper) == ModifierKey::Alt);
    assert(defaults.KeyOf(ModifierFunction::Pan) == ModifierKey::Space);
    assert(defaults.Binding(PenButton::Lower).action == PenButtonAction::ContextMenu);
    assert(defaults.Binding(PenButton::Upper).action == PenButtonAction::Pan);

    // Conta-gotas vale com qualquer ferramenta: briga com o Shift da reta. Reta e somar seleção
    // nunca valem juntas: dividem o Shift.
    assert(FindModifierConflict(defaults, ModifierFunction::TempEyedropper, ModifierKey::Shift) ==
           ModifierFunction::StraightLine);
    assert(!FindModifierConflict(defaults, ModifierFunction::SelectionAdd, ModifierKey::Shift));
    assert(!FindModifierConflict(defaults, ModifierFunction::StraightLine, ModifierKey::None));
    assert(!ModifierKeyAllowed(ModifierFunction::StraightLine, ModifierKey::Space));
    assert(ModifierKeyAllowed(ModifierFunction::Pan, ModifierKey::Space));

    InputSettings custom;
    custom.modifiers[static_cast<size_t>(ModifierFunction::StraightLine)] = ModifierKey::None;
    custom.modifiers[static_cast<size_t>(ModifierFunction::TempEyedropper)] = ModifierKey::Shift;
    custom.pen_buttons[0] = PenButtonBinding{PenButtonAction::Shortcut, "edit.undo"};
    custom.use_wintab = true;   // F59
    assert(IsValidInputSettings(custom));
    // O conta-gotas cede à seleção e ao transformar: dividem o Shift sem conflito.
    assert(!FindModifierConflict(custom, ModifierFunction::SelectionAdd, ModifierKey::Shift));
    assert(!FindModifierConflict(custom, ModifierFunction::TransformKeepAspect, ModifierKey::Shift));

    std::ostringstream out;
    UserSettingsInputIO::Write(out, InputSettings{});
    assert(out.str().empty());   // padrão não grava nada
    UserSettingsInputIO::Write(out, custom);
    const std::string bytes = out.str();
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
    assert(UserSettingsInputIO::ChunkBytes(data, bytes.size()) == bytes.size());
    InputSettings read;
    assert(UserSettingsInputIO::Read(data, bytes.size(), read) && read == custom);

    // Só a opção de WinTab já difere do padrão: precisa gravar e voltar.
    InputSettings wintab_only;
    wintab_only.use_wintab = true;
    std::ostringstream wintab_out;
    UserSettingsInputIO::Write(wintab_out, wintab_only);
    assert(!wintab_out.str().empty());
    const std::string wintab_bytes = wintab_out.str();
    InputSettings wintab_read;
    assert(UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(wintab_bytes.data()),
                                     wintab_bytes.size(), wintab_read) &&
           wintab_read.use_wintab);
    assert(wintab_read == wintab_only);

    // A fila do traço pesado é ligada de fábrica; desligada, difere do padrão e tem de ir e voltar.
    // Arquivo que não traz a opção (o padrão, que não grava nada) fica com ela ligada.
    assert(InputSettings{}.stroke_queue);
    InputSettings no_queue;
    no_queue.stroke_queue = false;
    std::ostringstream no_queue_out;
    UserSettingsInputIO::Write(no_queue_out, no_queue);
    const std::string no_queue_bytes = no_queue_out.str();
    assert(!no_queue_bytes.empty());
    InputSettings no_queue_read;
    assert(UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(no_queue_bytes.data()),
                                     no_queue_bytes.size(), no_queue_read) &&
           !no_queue_read.stroke_queue);
    assert(no_queue_read == no_queue);
    assert(wintab_read.stroke_queue);   // gravado sem mexer na fila: volta ligada

    // A pincelada em segundo plano é experimental e vem desligada; ligada, vai e volta sozinha.
    assert(!InputSettings{}.stroke_worker && !no_queue_read.stroke_worker);
    InputSettings worker_on;
    worker_on.stroke_worker = true;
    std::ostringstream worker_out;
    UserSettingsInputIO::Write(worker_out, worker_on);
    const std::string worker_bytes = worker_out.str();
    InputSettings worker_read;
    assert(UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(worker_bytes.data()),
                                     worker_bytes.size(), worker_read) &&
           worker_read == worker_on);

    // Arquivo de antes do menu na caneta: "Nenhum" era o padrão e vira o novo; escolhido agora, fica.
    InputSettings none;
    none.pen_buttons[0] = PenButtonBinding{};
    std::ostringstream none_out;
    UserSettingsInputIO::Write(none_out, none);
    std::string none_bytes = none_out.str();
    const auto read_none = [&none_bytes]() {
        InputSettings result;
        const bool ok = UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(none_bytes.data()), none_bytes.size(), result);
        assert(ok);
        (void)ok;
        return result.Binding(PenButton::Lower).action;
    };
    assert(read_none() == PenButtonAction::None);
    constexpr size_t kTailBytes = 8;   // sentidos, opções, 2 reservados e o CRC
    const size_t tail_at = none_bytes.size() - kTailBytes;
    none_bytes[tail_at + 1] = 0;   // as opções como a versão anterior gravava
    const uint32_t old_crc = ComputeCrc32(none_bytes.data() + tail_at, kTailBytes / 2);
    std::memcpy(none_bytes.data() + tail_at + kTailBytes / 2, &old_crc, sizeof(old_crc));
    assert(read_none() == PenButtonAction::ContextMenu);

    std::string corrupt = bytes;
    corrupt[corrupt.size() / 2] ^= 0x5A;
    InputSettings untouched;
    assert(!UserSettingsInputIO::Read(reinterpret_cast<const uint8_t*>(corrupt.data()), corrupt.size(),
                                      untouched));
    assert(untouched == InputSettings{});

    InputSettings conflicting = custom;
    conflicting.modifiers[static_cast<size_t>(ModifierFunction::StraightLine)] = ModifierKey::Shift;
    assert(!IsValidInputSettings(conflicting));
    UserSettings settings;
    settings.input = conflicting;
    UserSettingsIO::Sanitize(settings);
    assert(settings.input == InputSettings{});   // conflito não chega ao canvas
}

// Teste 2 — página das Preferências: conflito recusado com aviso, Nenhuma libera a tecla, atalho
// sem ação escolhida pega uma válida, restaurar volta aos padrões.
void TestPreferencesPage() {
    std::cout << "[2] pagina Caneta e teclas: conflito, Nenhuma, atalho..." << std::endl;
    InputPreferencesPage page{InputSettings{}};
    std::vector<QString> refusals;
    QObject::connect(&page, &InputPreferencesPage::assignmentRefused,
                     [&refusals](const QString& message) { refusals.push_back(message); });

    assert(!page.TryAssignModifier(ModifierFunction::TempEyedropper, ModifierKey::Shift));
    assert(refusals.size() == 1 && refusals[0].contains(QStringLiteral("Reta")));
    assert(page.Edited().KeyOf(ModifierFunction::TempEyedropper) == ModifierKey::Alt);
    assert(page.ModifierCombo(ModifierFunction::TempEyedropper)->currentText() == QStringLiteral("Alt"));

    assert(page.TryAssignModifier(ModifierFunction::StraightLine, ModifierKey::None));
    assert(page.TryAssignModifier(ModifierFunction::TempEyedropper, ModifierKey::Shift));
    assert(page.ModifierCombo(ModifierFunction::StraightLine)->currentText() == QStringLiteral("Nenhuma"));
    // Espaço nem aparece fora da mão.
    assert(page.ModifierCombo(ModifierFunction::StraightLine)->findText(QStringLiteral("Espaço")) < 0);
    assert(page.ModifierCombo(ModifierFunction::Pan)->findText(QStringLiteral("Espaço")) >= 0);

    page.SetPenButton(PenButton::Lower, PenButtonBinding{PenButtonAction::Shortcut, {}});
    assert(!page.Edited().Binding(PenButton::Lower).shortcut_key.empty());
    page.SetPenButton(PenButton::Lower, PenButtonBinding{PenButtonAction::Shortcut, "edit.undo"});
    assert(page.PenShortcutCombo(PenButton::Lower)->currentData().toString() == QStringLiteral("edit.undo"));
    assert(IsValidInputSettings(page.Edited()));

    // F59: a caixa edita use_wintab; fora do Windows ela fica escondida.
    assert(!page.UseWinTab());
    page.SetUseWinTab(true);
    assert(page.UseWinTab() && page.WinTabCheck()->isChecked());
    page.WinTabCheck()->setChecked(false);
    assert(!page.Edited().use_wintab);
#if !defined(Q_OS_WIN)
    assert(page.WinTabCheck()->isHidden());
#endif

    // A caixa do traço pesado edita stroke_queue; vem marcada e "restaurar" a marca de novo.
    assert(page.Edited().stroke_queue && page.StrokeQueueCheck()->isChecked());
    page.StrokeQueueCheck()->setChecked(false);
    assert(!page.Edited().stroke_queue);
    page.SetStrokeQueue(true);
    assert(page.StrokeQueueCheck()->isChecked());
    page.SetStrokeQueue(false);
    assert(!page.StrokeQueueCheck()->isChecked() && !page.Edited().stroke_queue);

    // A caixa experimental da pincelada em segundo plano vem desmarcada e edita stroke_worker.
    assert(!page.Edited().stroke_worker && !page.StrokeWorkerCheck()->isChecked());
    page.StrokeWorkerCheck()->setChecked(true);
    assert(page.Edited().stroke_worker);
    page.SetStrokeWorker(false);
    assert(!page.StrokeWorkerCheck()->isChecked());

    // O botão de restaurar volta as teclas e não mexe no traço pesado, que aparece em outra aba.
    const auto buttons = page.findChildren<QPushButton*>();
    assert(buttons.size() == 1);
    buttons.front()->click();
    InputSettings expected;
    expected.stroke_queue = false;
    assert(page.Edited() == expected);

    page.SetSettings(InputSettings{});
    assert(page.Edited() == InputSettings{});
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    QPointingDevice pen{"Caneta", 201, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3};

    Window() : canvas(*InitWindow(main).GetCanvasWidget()) {}

    static StartMain& InitWindow(StartMain& window) {
        window.SettingsStore().ResetToDefaults();
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        return window;
    }

    void Apply(const InputSettings& input) {
        UserSettings settings = main.SettingsStore().Settings();
        settings.input = input;
        main.SettingsStore().SetSettings(settings);
        QApplication::processEvents();
        assert(canvas.GetInputSettings() == input);
    }

    QPointF Screen(Vec2 c) const {
        const Vec2 s = canvas.CanvasToScreen(c, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        return QPointF(s.x, s.y);
    }

    // Traço de caneta com `extra` (botão lateral) segurado; `tip` = a ponta encosta na mesa.
    void PenGesture(Vec2 a, Vec2 b, Qt::MouseButton extra, bool tip) {
        const Qt::MouseButtons held = tip ? (Qt::MouseButtons(extra) | Qt::LeftButton) : Qt::MouseButtons(extra);
        const double pressure = tip ? kPenPressure : 0.0;
        const Qt::MouseButton pressed = tip && extra == Qt::NoButton ? Qt::LeftButton : extra;
        const QEvent::Type types[] = {QEvent::TabletPress, QEvent::TabletMove, QEvent::TabletMove,
                                      QEvent::TabletRelease};
        const Vec2 points[] = {a, Vec2((a.x + b.x) * 0.5, (a.y + b.y) * 0.5), b, b};
        for (int i = 0; i < 4; ++i) {
            const QPointF p = Screen(points[i]);
            const bool release = types[i] == QEvent::TabletRelease;
            QTabletEvent ev(types[i], &pen, p, p, release ? 0.0 : pressure, 0.0f, 0.0f, 0.0f, 0.0, 0.0f,
                            Qt::NoModifier, pressed, release ? Qt::NoButton : held);
            QApplication::sendEvent(&canvas, &ev);
        }
        QApplication::processEvents();
    }

    void MouseClick(Vec2 c, Qt::KeyboardModifiers mods) {
        const QPointF p = Screen(c);
        QMouseEvent press(QEvent::MouseButtonPress, p, p, Qt::LeftButton, Qt::LeftButton, mods);
        QApplication::sendEvent(&canvas, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, p, p, Qt::LeftButton, Qt::NoButton, mods);
        QApplication::sendEvent(&canvas, &release);
        QApplication::processEvents();
    }

    uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }
};

// Teste 3 — botões da caneta na janela real: de fábrica o de baixo abre o menu (antes pintava) e o
// de cima move a tela; Atalho = Desfazer desfaz; Borracha enquanto segura apaga e volta ao pincel.
void TestPenButtons() {
    std::cout << "[3] botoes da caneta: nenhum, mao, atalho e borracha..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();

    w.PenGesture(Vec2(40, 40), Vec2(160, 60), Qt::RightButton, true);
    assert(w.Hash() == blank);   // o botão de baixo não pinta mais

    const Vec2 pan_before = w.canvas.ViewportPan();
    w.PenGesture(Vec2(200, 200), Vec2(260, 240), Qt::MiddleButton, false);
    assert(w.Hash() == blank);
    assert(w.canvas.ViewportPan().x != pan_before.x || w.canvas.ViewportPan().y != pan_before.y);

    w.PenGesture(Vec2(40, 100), Vec2(200, 100), Qt::NoButton, true);   // a ponta pinta
    const uint64_t painted = w.Hash();
    assert(painted != blank);

    InputSettings input;
    input.pen_buttons[static_cast<size_t>(PenButton::Lower)] =
        PenButtonBinding{PenButtonAction::Shortcut, "edit.undo"};
    w.Apply(input);
    w.PenGesture(Vec2(300, 300), Vec2(300, 300), Qt::RightButton, false);
    assert(w.Hash() == blank);   // Desfazer pelo botão
    w.PenGesture(Vec2(40, 100), Vec2(200, 100), Qt::NoButton, true);
    assert(w.Hash() == painted);

    input.pen_buttons[static_cast<size_t>(PenButton::Lower)] = PenButtonBinding{PenButtonAction::EraserHold, {}};
    w.Apply(input);
    w.PenGesture(Vec2(120, 60), Vec2(120, 140), Qt::RightButton, true);   // cruza o traço apagando
    const uint64_t erased = w.Hash();
    assert(erased != painted && erased != blank);
    assert(w.main.GetToolPanelWidget()->CurrentToolId() == ToolId::Pen);   // soltou: voltou ao pincel
}

// O botão de baixo abre o menu do canvas: pairando, com a ponta na mesa e com a mão andando; nunca no meio
// de um traço. Com "Nenhum" não abre.
void TestPenMenu() {
    std::cout << "[3b] botao de baixo abre o menu do canvas..." << std::endl;
    Window w;
    const uint64_t blank = w.Hash();
    const auto opened = []() {
        QWidget* menu = QApplication::activePopupWidget();
        if (menu) {
            menu->close();
            QApplication::processEvents();
        }
        return menu != nullptr;
    };
    for (const bool tip : {false, true}) {
        for (const double drift : {0.0, 12.0, 60.0}) {
            w.PenGesture(Vec2(200, 200), Vec2(200 + drift, 200), Qt::RightButton, tip);
            assert(opened());
        }
    }
    assert(w.Hash() == blank);

    const auto send = [&w](QEvent::Type type, Vec2 c, double pressure, Qt::MouseButton button, Qt::MouseButtons held) {
        const QPointF p = w.Screen(c);
        QTabletEvent ev(type, &w.pen, p, p, pressure, 0.0f, 0.0f, 0.0f, 0.0, 0.0f, Qt::NoModifier, button, held);
        QApplication::sendEvent(&w.canvas, &ev);
    };
    // Driver que manda o botão como clique de um mouse virtual, com a caneta andando no meio (log de uso
    // real): abre. Sem a caneta, o mesmo movimento é arrasto; com a ponta encostando, é traço.
    enum class During { PenHover, NoPen, PenTouch };
    for (const During during : {During::PenHover, During::NoPen, During::PenTouch}) {
        const QPointF from = w.Screen(Vec2(200, 200));
        const QPointF to = from + QPointF(60, 0);
        QMouseEvent press(QEvent::MouseButtonPress, from, from, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&w.canvas, &press);
        if (during != During::NoPen) {
            send(QEvent::TabletMove, Vec2(220, 200), 0, Qt::NoButton, Qt::NoButton);
        }
        if (during == During::PenTouch) {
            send(QEvent::TabletPress, Vec2(220, 200), kPenPressure, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::TabletRelease, Vec2(220, 200), 0, Qt::LeftButton, Qt::NoButton);
        }
        QMouseEvent move(QEvent::MouseMove, to, to, Qt::NoButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&w.canvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, to, to, Qt::RightButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&w.canvas, &release);
        QApplication::processEvents();
        assert(opened() == (during == During::PenHover));
    }

    // Botão apertado sem querer no meio do traço.
    send(QEvent::TabletPress, Vec2(40, 40), kPenPressure, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::TabletMove, Vec2(80, 40), kPenPressure, Qt::NoButton, Qt::LeftButton);
    send(QEvent::TabletPress, Vec2(80, 40), kPenPressure, Qt::RightButton, Qt::LeftButton | Qt::RightButton);
    send(QEvent::TabletRelease, Vec2(80, 40), kPenPressure, Qt::RightButton, Qt::LeftButton);
    assert(!opened());
    send(QEvent::TabletRelease, Vec2(80, 40), 0, Qt::LeftButton, Qt::NoButton);
    QApplication::processEvents();

    // O soltar do botão se perdeu (a caneta saiu da mesa): o traço seguinte pinta.
    const uint64_t before = w.Hash();
    send(QEvent::TabletPress, Vec2(200, 200), 0, Qt::RightButton, Qt::RightButton);
    w.PenGesture(Vec2(40, 160), Vec2(200, 160), Qt::NoButton, true);
    assert(!opened() && w.Hash() != before);

    InputSettings none;
    none.pen_buttons[static_cast<size_t>(PenButton::Lower)] = PenButtonBinding{};
    w.Apply(none);
    w.PenGesture(Vec2(200, 200), Vec2(200, 200), Qt::RightButton, false);
    assert(!opened());
}

// Teste 4 — o pedido: tirar o Shift da reta e pôr o Shift no conta-gotas.
void TestRemappedShift() {
    std::cout << "[4] Shift fora da reta e no conta-gotas..." << std::endl;
    Window w;
    w.PenGesture(Vec2(40, 40), Vec2(120, 40), Qt::NoButton, true);
    const uint64_t one_stroke = w.Hash();

    InputSettings input;
    input.modifiers[static_cast<size_t>(ModifierFunction::StraightLine)] = ModifierKey::None;
    input.modifiers[static_cast<size_t>(ModifierFunction::TempEyedropper)] = ModifierKey::Shift;
    w.Apply(input);

    int previews = 0;
    int picks = 0;
    QObject::connect(&w.canvas, &CanvasWidget::colorPreviewed, [&previews](Color32) { ++previews; });
    QObject::connect(&w.canvas, &CanvasWidget::colorPicked, [&picks](Color32) { ++picks; });
    w.MouseClick(Vec2(300, 200), Qt::ShiftModifier);
    assert(w.Hash() == one_stroke);   // nem reta, nem ponto: Shift agora é conta-gotas
    assert(previews >= 1 && picks == 1);

    w.MouseClick(Vec2(300, 200), Qt::AltModifier);   // Alt ficou livre: clique comum pinta
    assert(w.Hash() != one_stroke);

    // Na seleção o Shift continua somando: o conta-gotas cede à ferramenta.
    w.main.GetToolPanelWidget()->SelectTool(ToolId::SelectRect);
    QApplication::processEvents();
    assert(!w.canvas.TempEyedropperHeld(Qt::ShiftModifier));
    w.main.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    QApplication::processEvents();
    assert(w.canvas.TempEyedropperHeld(Qt::ShiftModifier));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestModelAndChunk();
    TestPreferencesPage();
    TestPenButtons();
    TestPenMenu();
    TestRemappedShift();

    std::cout << "[PASS] PenButtonsUi: all 4 checks passed." << std::endl;
    return 0;
}
