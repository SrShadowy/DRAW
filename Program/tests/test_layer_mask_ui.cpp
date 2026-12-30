// F25 — máscara de camada na StartMain real, por eventos: criar pelo painel, pintar nela com o
// pincel (esconde) e com a borracha (devolve) sem tocar os pixels, alternar o alvo pelo botão da
// linha, mover a camada e desfazer levando a máscara junto, simetria na máscara e aplicar.
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/layers/layer_mask.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/tools/gradient_tool.hpp"
#include "../src/tools/selection_tool.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/canvas/canvas_symmetry_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/layers/layer_mask_actions.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 900;
constexpr int kTestWindowHeight = 700;
constexpr double kTestBrushSize = 12.0;
constexpr Color32 kInk(200, 40, 40, 255);
// Na máscara a cor do pincel é o valor: preto esconde tudo, branco revela, cinza fica no meio.
constexpr Color32 kMaskBlack(0, 0, 0, 255);
constexpr Color32 kMaskWhite(255, 255, 255, 255);
constexpr Color32 kMaskGray(128, 128, 128, 255);
constexpr int kGrayHide = 127;          // 255 − 128
constexpr int kHideTolerance = 2;       // o dither do carimbo oscila um nível

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& tools;
    LayerPanelWidget& layers;
    BrushEngine& engine;
    Vec2 center;   // centro da folha, em px de canvas
    BrushParams pen;
    BrushParams eraser;

    Window()
        : canvas(*InitWindow(main).GetCanvasWidget()),
          tools(*main.GetToolPanelWidget()),
          layers(*main.GetLayerPanelWidget()),
          engine(main.GetBrushEngine()) {
        canvas.ZoomReset();
        QApplication::processEvents();
        center = Vec2(Doc().Width() * 0.5, Doc().Height() * 0.5);
        // Pincéis conhecidos, direto no motor: os gravados variam entre execuções e outro teste
        // rodando ao mesmo tempo pode mudá-los.
        pen = engine.Params();
        pen.mode = BrushPaintMode::Color;
        pen.size = kTestBrushSize;
        pen.hardness = 1.0;
        pen.density = 1.0;
        eraser = pen;
        eraser.mode = BrushPaintMode::Eraser;
        eraser.size = kTestBrushSize * 2;
        engine.SetParams(pen);
        engine.SetActiveColor(kInk);   // cor que não se confunde com o papel
    }

    ~Window() {
        tools.SelectTool(ToolId::Pen);   // a ferramenta ativa é lembrada entre execuções
        QApplication::processEvents();
        main.SettingsStore().ResetToDefaults();
    }

    static StartMain& InitWindow(StartMain& window) {
        window.SettingsStore().ResetToDefaults();
        window.resize(kTestWindowWidth, kTestWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        return window;
    }

    [[nodiscard]] Canvas& Doc() { return *canvas.GetCanvas(); }
    [[nodiscard]] Layer* Active() { return Doc().ActiveLayer(); }
    [[nodiscard]] HistoryManager* History() { return &canvas.History(); }

    void Select(ToolId id) {
        tools.SelectTool(id);
        QApplication::processEvents();
        if (id == ToolId::Pen) {
            engine.SetParams(pen);
        } else if (id == ToolId::Eraser) {
            engine.SetParams(eraser);
        }
    }

    void Mouse(QEvent::Type type, Vec2 canvas_point) {
        const Vec2 s = canvas.CanvasToScreen(canvas_point, Vec2(canvas.width() * 0.5, canvas.height() * 0.5));
        const QPointF at(s.x, s.y);
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, at, at, Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    void Drag(const std::vector<Vec2>& path) {
        for (size_t i = 0; i < path.size(); ++i) {
            Mouse(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, path[i]);
        }
        Mouse(QEvent::MouseButtonRelease, path.back());
        QApplication::processEvents();
    }

    // Traço horizontal de 100 px, `dy` abaixo do centro, começando `dx` à direita dele.
    void Line(double dx, double dy) {
        Drag({center + Vec2(dx, dy), center + Vec2(dx + 50, dy), center + Vec2(dx + 100, dy)});
    }

    [[nodiscard]] Color32 Seen(Vec2 offset) {
        const Vec2 p = center + offset;
        return Doc().SampleCompositedPixel(static_cast<int32_t>(p.x), static_cast<int32_t>(p.y));
    }
    [[nodiscard]] bool SeesPaper(Vec2 offset) {
        const Color32 seen = Seen(offset);
        const Color32 paper = Doc().PaperColor();
        return seen.r == paper.r && seen.g == paper.g && seen.b == paper.b;
    }

    // Quanto a máscara esconde no ponto (0 = nada, 255 = tudo).
    [[nodiscard]] int MaskHide(Vec2 offset) {
        const Vec2 p = center + offset;
        return Active()->MaskGrid().GetPixel(static_cast<int32_t>(p.x), static_cast<int32_t>(p.y)).a;
    }

    uint64_t Pixels() { return TestHash::HashCanvasPixels(Doc()); }
    uint64_t Mask() {
        uint64_t h = TestHash::kFnvOffset;
        const Layer* layer = Active();
        TestHash::Mix(h, layer->HasMask() ? 1 : 0);
        std::vector<uint64_t> keys;
        for (const auto& [key, tile] : layer->MaskGrid().Tiles()) {
            keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end());
        for (uint64_t key : keys) {
            const Tile* tile = layer->MaskGrid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
            TestHash::Mix(h, key);
            for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                TestHash::Mix(h, tile->Data()[i].a);
            }
        }
        return h;
    }
    [[nodiscard]] size_t UndoSteps() { return canvas.History().UndoSteps(); }
    // O botão da máscara na linha da camada (nullptr se nenhuma linha o mostra). As linhas antigas
    // são apagadas depois (deleteLater): despacha essas remoções antes de procurar.
    [[nodiscard]] QPushButton* MaskButton() {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return layers.GetListLayers()->findChild<QPushButton*>(QStringLiteral("layerMaskButton"));
    }
};

// Teste 1 — criar pelo painel, pintar na máscara (esconde), borracha (devolve), desfazer, e o botão
// da linha trocando o alvo de volta para os pixels.
void TestPaintOnMask() {
    std::cout << "[1] criar, pincel esconde, borracha devolve, botao da linha..." << std::endl;
    Window w;
    w.Line(-50, 0);   // uma faixa de tinta pelo centro
    const uint64_t painted = w.Pixels();
    assert(!w.SeesPaper(Vec2(0, 0)));
    assert(w.MaskButton() == nullptr);

    size_t steps = w.UndoSteps();
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    assert(w.Active()->HasMask() && w.Active()->PaintsOnMask());   // quem cria já pinta nela
    assert(w.UndoSteps() == steps + 1 && w.Pixels() == painted && !w.SeesPaper(Vec2(0, 0)));
    assert(w.MaskButton() != nullptr);
    const uint64_t empty_mask = w.Mask();
    w.engine.SetActiveColor(kMaskBlack);

    // Um traço vertical cruzando a faixa: esconde onde passa, sem tocar os pixels.
    steps = w.UndoSteps();
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    assert(w.Pixels() == painted);
    assert(w.SeesPaper(Vec2(0, 0)));          // escondido no cruzamento
    assert(!w.SeesPaper(Vec2(30, 0)));        // o resto da faixa segue à mostra
    assert(w.UndoSteps() == steps + 1);
    const uint64_t hidden_mask = w.Mask();
    assert(hidden_mask != empty_mask);

    w.canvas.Undo();
    assert(w.Mask() == empty_mask && !w.SeesPaper(Vec2(0, 0)));
    w.canvas.Redo();
    assert(w.Mask() == hidden_mask && w.SeesPaper(Vec2(0, 0)));

    // A borracha devolve.
    w.Select(ToolId::Eraser);
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    assert(!w.SeesPaper(Vec2(0, 0)) && w.Pixels() == painted);

    // Botão da linha: o alvo volta para os pixels, e a borracha agora apaga de verdade.
    w.MaskButton()->click();
    QApplication::processEvents();
    assert(!w.Active()->PaintsOnMask() && w.Active()->HasMask());
    const uint64_t mask_before = w.Mask();
    w.Drag({w.center + Vec2(30, -40), w.center + Vec2(30, 0), w.center + Vec2(30, 40)});
    assert(w.Pixels() != painted && w.Mask() == mask_before && w.SeesPaper(Vec2(30, 0)));
}

// Teste 2 — mover a camada leva a máscara, e o desfazer devolve as duas (era só a tinta).
void TestMoveCarriesMask() {
    std::cout << "[2] mover leva a mascara; desfazer devolve tinta e mascara..." << std::endl;
    Window w;
    w.Line(-50, 0);
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    w.engine.SetActiveColor(kMaskBlack);
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    const uint64_t pixels = w.Pixels();
    const uint64_t mask = w.Mask();
    assert(w.SeesPaper(Vec2(0, 0)) && !w.SeesPaper(Vec2(30, 0)));

    constexpr int kShift = 30;
    w.canvas.MoveActiveLayer(kShift, 0);   // o ajuste fino do painel e das setas
    assert(w.Pixels() != pixels && w.Mask() != mask);
    assert(w.SeesPaper(Vec2(kShift, 0)));        // o furo andou junto
    assert(!w.SeesPaper(Vec2(0, 0)));
    w.canvas.Undo();
    assert(w.Pixels() == pixels && w.Mask() == mask);

    // Arrastando com a ferramenta Mover.
    w.Select(ToolId::Move);
    w.Drag({w.center + Vec2(0, 60), w.center + Vec2(10, 60), w.center + Vec2(kShift, 60)});
    assert(w.SeesPaper(Vec2(kShift, 0)) && w.Mask() != mask);
    w.canvas.Undo();
    assert(w.Pixels() == pixels && w.Mask() == mask);
}

// Teste 3 — simetria pintando na máscara (as cópias também escondem, num passo só) e aplicar.
void TestSymmetryAndApply() {
    std::cout << "[3] simetria na mascara e aplicar..." << std::endl;
    Window w;
    w.Line(-90, -30);
    w.Line(-10, -30);   // faixa larga, dos dois lados do eixo
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    const uint64_t pixels = w.Pixels();
    const uint64_t empty_mask = w.Mask();
    w.engine.SetActiveColor(kMaskBlack);

    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LeftRight, kDefaultRadialCount);
    const size_t steps = w.UndoSteps();
    w.Drag({w.center + Vec2(-60, -60), w.center + Vec2(-60, -30), w.center + Vec2(-60, 0)});
    assert(w.UndoSteps() == steps + 1 && w.Pixels() == pixels);
    assert(w.SeesPaper(Vec2(-60, -30)) && w.SeesPaper(Vec2(60, -30)));   // o original e a cópia
    assert(!w.SeesPaper(Vec2(0, -30)));
    w.canvas.Undo();
    assert(w.Mask() == empty_mask && !w.SeesPaper(Vec2(60, -30)));
    w.canvas.Redo();
    CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);

    // Aplicar: o canvas fica igual e os pixels escondidos somem de verdade.
    LayerMaskActions::Apply(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    assert(!w.Active()->HasMask() && w.MaskButton() == nullptr);
    assert(w.Pixels() != pixels && w.SeesPaper(Vec2(-60, -30)) && !w.SeesPaper(Vec2(0, -30)));
    w.canvas.Undo();
    assert(w.Active()->HasMask() && w.Pixels() == pixels);

    LayerMaskActions::Remove(w.layers, w.Doc(), w.History(), w.Active());
    assert(!w.Active()->HasMask() && !w.SeesPaper(Vec2(-60, -30)));   // sem máscara, tudo volta
}

// Teste 4 — o valor da cor decide, como no Photoshop: preto esconde, branco devolve, cinza deixa
// meio à mostra; e pintar de novo com a mesma cor não passa do valor dela.
void TestMaskValueFollowsColor() {
    std::cout << "[4] na mascara: preto esconde, branco revela, cinza no meio..." << std::endl;
    Window w;
    w.Line(-50, 0);
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    const uint64_t pixels = w.Pixels();
    const std::vector<Vec2> cross = {w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)};

    w.engine.SetActiveColor(kMaskBlack);
    w.Drag(cross);
    assert(w.MaskHide(Vec2(0, 0)) == 255 && w.SeesPaper(Vec2(0, 0)));

    w.engine.SetActiveColor(kMaskWhite);
    w.Drag(cross);
    assert(w.MaskHide(Vec2(0, 0)) == 0 && !w.SeesPaper(Vec2(0, 0)));
    assert(w.Seen(Vec2(0, 0)) == w.Seen(Vec2(30, 0)));   // voltou a ser a tinta inteira

    // Cinza sobre área à mostra: sobe até o valor do cinza e para nele, por mais que se repita.
    w.engine.SetActiveColor(kMaskGray);
    w.Drag(cross);
    w.Drag(cross);
    w.Drag(cross);
    assert(std::abs(w.MaskHide(Vec2(0, 0)) - kGrayHide) <= kHideTolerance);
    const Color32 half = w.Seen(Vec2(0, 0));
    const Color32 full = w.Seen(Vec2(30, 0));
    const Color32 paper = w.Doc().PaperColor();
    assert(!w.SeesPaper(Vec2(0, 0)) && half != full);
    assert(half.g > full.g && half.g < paper.g);   // entre a tinta e o papel

    // Cinza sobre área escondida: desce até o mesmo valor.
    w.engine.SetActiveColor(kMaskBlack);
    w.Drag(cross);
    w.engine.SetActiveColor(kMaskGray);
    w.Drag(cross);
    w.Drag(cross);
    w.Drag(cross);
    assert(std::abs(w.MaskHide(Vec2(0, 0)) - kGrayHide) <= kHideTolerance);
    assert(w.Pixels() == pixels);   // os pixels da camada nunca mudaram
}

// Teste 5 — Ctrl+T leva a máscara junto com os pixels; desfazer e cancelar devolvem as duas.
void TestTransformCarriesMask() {
    std::cout << "[5] Ctrl+T leva a mascara; desfazer e cancelar devolvem..." << std::endl;
    constexpr int kShiftDown = 60;
    Window w;
    w.Line(-50, 0);
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    w.engine.SetActiveColor(kMaskBlack);
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    const uint64_t pixels = w.Pixels();
    const uint64_t mask = w.Mask();
    assert(w.SeesPaper(Vec2(0, 0)) && !w.SeesPaper(Vec2(30, 0)));

    // Cancelar: nada muda.
    w.canvas.StartTransform();
    assert(w.canvas.IsTransformActive());
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.canvas.CancelTransform();
    assert(w.Pixels() == pixels && w.Mask() == mask);

    // Confirmar: a faixa desce e o trecho escondido desce com ela.
    const size_t steps = w.UndoSteps();
    w.canvas.StartTransform();
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.canvas.ConfirmTransform();
    QApplication::processEvents();
    assert(w.UndoSteps() == steps + 1);
    assert(w.SeesPaper(Vec2(30, 0)) && !w.SeesPaper(Vec2(30, kShiftDown)));   // a tinta desceu
    assert(w.MaskHide(Vec2(0, kShiftDown)) == 255 && w.SeesPaper(Vec2(0, kShiftDown)));
    assert(w.MaskHide(Vec2(0, 0)) == 0);              // de onde saiu, a máscara não esconde mais
    assert(w.MaskHide(Vec2(0, -30)) == 255);          // fora do quadro, a máscara ficou onde estava

    w.canvas.Undo();
    assert(w.Pixels() == pixels && w.Mask() == mask);
    w.canvas.Redo();
    assert(w.MaskHide(Vec2(0, kShiftDown)) == 255 && w.MaskHide(Vec2(0, 0)) == 0);
}

// Teste 6 — trocar de camada no meio do Ctrl+T: confirmar grava na camada em que o gesto começou.
void TestTransformKeepsItsLayer() {
    std::cout << "[6] Ctrl+T confirma na camada do comeco, mesmo trocando de camada..." << std::endl;
    constexpr int kShiftDown = 60;
    Window w;
    w.Line(-50, 0);
    Layer* first = w.Active();
    const int first_id = first->Id();
    Layer* other = w.Doc().AddLayer("Outra").get();
    w.Doc().SetActiveLayerIndex(static_cast<size_t>(w.Doc().FindLayerIndexById(first_id)));
    const uint64_t pixels = w.Pixels();

    w.canvas.StartTransform();
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.Doc().SetActiveLayerIndex(static_cast<size_t>(w.Doc().FindLayerIndexById(other->Id())));
    assert(w.Active() == other);
    const size_t steps = w.UndoSteps();
    w.canvas.ConfirmTransform();
    QApplication::processEvents();

    assert(other->Grid().ActiveTileCount() == 0);                       // nada caiu na outra camada
    first = w.Doc().FindLayerById(first_id);
    assert(first && first->Grid().ActiveTileCount() > 0);
    assert(w.SeesPaper(Vec2(30, 0)) && !w.SeesPaper(Vec2(30, kShiftDown)));
    assert(w.UndoSteps() == steps + 1);
    w.canvas.Undo();                                                     // o desfazer é da camada certa
    assert(w.Pixels() == pixels && other->Grid().ActiveTileCount() == 0);
}

// Cor na TELA (com as sobreposições) no ponto `offset` do centro da folha.
QColor OnScreen(Window& w, Vec2 offset) {
    QApplication::processEvents();
    const Vec2 s = w.canvas.CanvasToScreen(w.center + offset, Vec2(w.canvas.width() * 0.5, w.canvas.height() * 0.5));
    const QImage shot = w.canvas.grab().toImage();
    return shot.pixelColor(static_cast<int>(s.x * shot.devicePixelRatio()), static_cast<int>(s.y * shot.devicePixelRatio()));
}

QAction* ActionNamed(StartMain& window, const char* name) {
    auto* action = window.findChild<QAction*>(QString::fromLatin1(name));
    assert(action);
    return action;
}

// Teste 7 — a máscara aparece em vermelho enquanto se pinta nela, dá para ocultar, e "ver só a
// máscara" a mostra em cinza. Nada disso muda o documento.
void TestMaskIsVisible() {
    std::cout << "[7] mascara visivel no canvas, ocultar e ver so ela..." << std::endl;
    Window w;
    w.canvas.SetViewportZoom(1.0);
    const Vec2 hidden(0, 30);    // onde a máscara vai esconder, fora da tinta
    const Vec2 shown(60, 30);
    const QColor paper = OnScreen(w, hidden);
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    w.engine.SetActiveColor(kMaskBlack);
    const uint64_t pixels = w.Pixels();
    w.Drag({w.center + Vec2(0, 10), w.center + hidden, w.center + Vec2(0, 50)});
    w.Mouse(QEvent::MouseMove, w.center + Vec2(150, 150));   // o cursor longe do ponto medido
    const uint64_t mask = w.Mask();
    const size_t steps = w.UndoSteps();
    QAction* tint = ActionNamed(w.main, "actionVerMascaraVermelho");
    QAction* only = ActionNamed(w.main, "actionVerSoMascara");
    assert(tint->isChecked() && !only->isChecked());

    const QColor red = OnScreen(w, hidden);
    assert(red.red() > red.green() + 60 && red != paper);
    assert(OnScreen(w, shown) == paper);

    tint->trigger();   // ocultar
    assert(!tint->isChecked() && OnScreen(w, hidden) == paper);
    only->trigger();
    assert(OnScreen(w, hidden) == QColor(Qt::black) && OnScreen(w, shown) == QColor(Qt::white));
    only->trigger();
    tint->trigger();
    assert(OnScreen(w, hidden) == red);

    // Desfazer some com o vermelho; pintar na camada também (o aviso é de onde o pincel mexe).
    w.canvas.Undo();
    assert(OnScreen(w, hidden) == paper);
    w.canvas.Redo();
    assert(OnScreen(w, hidden) == red);
    LayerMaskActions::SetPaintTarget(w.layers, w.Active(), false);
    assert(OnScreen(w, hidden) == paper);
    assert(w.Mask() == mask && w.Pixels() == pixels && w.UndoSteps() == steps);
}

// Teste 8 — a miniatura da linha: mostra o que está pintado; Shift desativa, Alt vê só a máscara e
// clicar na de outra camada a ativa. Esconder a seleção e preencher na máscara, com desfazer.
void TestChipAndActions() {
    std::cout << "[8] miniatura, desativar, ver so a mascara e preencher nela..." << std::endl;
    Window w;
    w.Line(-50, 0);
    const uint64_t pixels = w.Pixels();
    Layer* layer = w.Active();
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), layer);
    const auto chip = [&]() {
        QPushButton* button = w.MaskButton();
        assert(button);
        return button->icon().pixmap(button->iconSize()).toImage();
    };
    const QImage empty = chip();
    assert(empty.pixelColor(empty.width() / 2, empty.height() / 2) == QColor(Qt::white));

    w.canvas.SelectAll();
    w.engine.SetActiveColor(kMaskBlack);
    w.canvas.FillSelection();
    QApplication::processEvents();
    const QImage full = chip();
    assert(full.pixelColor(full.width() / 2, full.height() / 2) == QColor(Qt::black));
    assert(w.SeesPaper(Vec2(0, 0)) && w.Pixels() == pixels);

    LayerMaskActions::OnChipClicked(w.layers, w.Doc(), w.History(), layer, Qt::ShiftModifier);
    assert(!layer->IsMaskActive() && !w.SeesPaper(Vec2(0, 0)) && chip() != full);
    w.canvas.Undo();
    assert(layer->IsMaskActive() && w.SeesPaper(Vec2(0, 0)) && chip() == full);
    w.canvas.Undo();   // o preencher
    assert(!w.SeesPaper(Vec2(0, 0)) && chip() == empty);

    LayerMaskActions::OnChipClicked(w.layers, w.Doc(), w.History(), layer, Qt::AltModifier);
    QAction* only = ActionNamed(w.main, "actionVerSoMascara");
    assert(only->isChecked() && layer->PaintsOnMask());
    LayerMaskActions::OnChipClicked(w.layers, w.Doc(), w.History(), layer, Qt::AltModifier);
    assert(!only->isChecked());

    w.Doc().AddLayer("Outra");
    w.layers.RefreshList();
    assert(w.Active() != layer);
    LayerMaskActions::OnChipClicked(w.layers, w.Doc(), w.History(), layer, Qt::NoModifier);
    assert(w.Active() == layer && layer->PaintsOnMask());
}

// Teste 9 — com a máscara como alvo, balde, degradê, preencher e limpar escrevem nela pela mesma
// regra de cor do pincel e não tocam os pixels.
void TestToolsWriteOnMask() {
    std::cout << "[9] balde, degrade, preencher e limpar na mascara..." << std::endl;
    constexpr int kSide = Tile::SIZE;
    constexpr Color32 kPaint(200, 60, 40, 255);
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = canvas.GetLayer(0);
    for (int y = 20; y < 120; ++y) {
        for (int x = 20; x < 120; ++x) {
            layer->Grid().SetPixel(x, y, kPaint);
        }
    }
    const uint64_t pixels = TestHash::HashCanvasPixels(canvas);
    assert(LayerMaskOps::Add(canvas, history, layer->Id()));
    layer->SetMaskPaintTarget(true);
    layer->SetLockTransparency(true);   // vale para os pixels, não para a máscara
    const auto hide = [&](int x, int y) { return static_cast<int>(layer->MaskGrid().GetPixel(x, y).a); };

    // Balde preto na área pintada: esconde só ela.
    assert(!BucketTool::Fill(canvas, 50, 50, kMaskBlack).IsEmpty());
    assert(hide(50, 50) == 255 && hide(119, 119) == 255 && hide(10, 10) == 0 && hide(120, 120) == 0);

    // Preencher de branco revela; cinza esconde em parte. Limpar devolve tudo.
    canvas.GetSelection().SelectRect(RectI(20, 20, 60, 60));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    {
        DocumentTransaction tx(canvas, history, "Preencher");
        SelectionTool::FillSelection(canvas, kMaskWhite, &old_tiles);
        tx.CaptureWrittenTiles(*layer, old_tiles);
        tx.Commit();
    }
    assert(hide(50, 50) == 0 && hide(70, 70) == 255);
    history.Undo(canvas);
    assert(hide(50, 50) == 255);
    history.Redo(canvas);
    assert(hide(50, 50) == 0);
    SelectionTool::FillSelection(canvas, kMaskGray);
    assert(hide(50, 50) == kGrayHide);
    canvas.GetSelection().Clear();
    SelectionTool::ClearSelectedPixels(canvas);
    assert(layer->MaskGrid().ActiveTileCount() == 0);

    // Degradê de branco a preto: a camada some aos poucos.
    GradientTool::Apply(canvas, Vec2(0, 0), Vec2(kSide, 0), kMaskWhite, kMaskBlack, GradientType::Linear);
    assert(hide(0, 100) == 0 && hide(kSide - 1, 100) > 250);
    assert(hide(64, 100) < hide(128, 100) && hide(128, 100) < hide(192, 100));
    assert(TestHash::HashCanvasPixels(canvas) == pixels);
}

// Teste 10 — ocultar o vermelho vale na próxima abertura, e o OK das Preferências não o traz de volta.
void TestTintChoiceIsRemembered() {
    std::cout << "[10] a escolha do vermelho e lembrada..." << std::endl;
    Window w;
    const auto tint_in = [](StartMain& window) {
        const bool shown = CanvasMaskOverlay::IsOn(*window.GetCanvasWidget(), MaskView::Tint);
        assert(ActionNamed(window, "actionVerMascaraVermelho")->isChecked() == shown);
        return shown;
    };
    assert(tint_in(w.main));
    ActionNamed(w.main, "actionVerMascaraVermelho")->trigger();
    w.main.SettingsStore().SaveNow();
    {
        StartMain reopened;
        assert(!tint_in(reopened));
    }
    QTimer::singleShot(0, &w.main, []() {
        QWidget* dialog = QApplication::activeModalWidget();
        assert(dialog);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
    assert(PreferencesDialog::Show(w.main));
    assert(!tint_in(w.main) && !w.main.SettingsStore().Settings().display.mask_tint);

    ActionNamed(w.main, "actionVerMascaraVermelho")->trigger();
    w.main.SettingsStore().SaveNow();
    StartMain shown_again;
    assert(tint_in(shown_again));
}

// Teste 11 — a prévia do Ctrl+T não mostra o que a máscara esconde.
void TestTransformPreviewIsMasked() {
    std::cout << "[11] previa do Ctrl+T: o que a mascara esconde continua escondido..." << std::endl;
    constexpr int kShiftDown = 60;
    Window w;
    w.Line(-50, 0);
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    w.engine.SetActiveColor(kMaskBlack);
    w.Drag({w.center + Vec2(-10, -40), w.center + Vec2(-10, 40)});
    LayerMaskActions::SetPaintTarget(w.layers, w.Active(), false);   // sem o vermelho por cima
    const QColor paper = OnScreen(w, Vec2(-10, 0));
    const QColor ink = OnScreen(w, Vec2(30, 0));
    assert(paper != ink);
    w.canvas.StartTransform();
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    assert(OnScreen(w, Vec2(-10, kShiftDown)) == paper && OnScreen(w, Vec2(30, kShiftDown)) == ink);
    w.canvas.ConfirmTransform();
    assert(OnScreen(w, Vec2(-10, kShiftDown)) == paper && OnScreen(w, Vec2(30, kShiftDown)) == ink);
}

// Teste 12 — máscara de pasta pela janela: o pincel pinta nela sem trocar de camada, e mover ou
// transformar a pasta a leva junto.
void TestFolderMask() {
    std::cout << "[12] mascara de pasta: pintar, miniatura, Ctrl+T e desfazer..." << std::endl;
    constexpr int kShiftDown = 60;
    Window w;
    w.Line(-50, 0);
    Layer* folder = w.Doc().AddFolder("Pasta").get();
    for (size_t i = 0; i < w.Doc().LayerCount(); ++i) {
        if (w.Doc().GetLayer(i)->Grid().ActiveTileCount() > 0) {
            w.Doc().GetLayer(i)->SetParentFolderId(folder->Id());
        }
    }
    w.Doc().SetActiveLayerIndex(static_cast<size_t>(w.Doc().FindLayerIndexById(folder->Id())));
    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), folder);
    QApplication::processEvents();
    assert(w.MaskButton() && folder->PaintsOnMask());
    const uint64_t pixels = w.Pixels();
    w.engine.SetActiveColor(kMaskBlack);
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    assert(w.Active() == folder && w.Pixels() == pixels);
    assert(w.MaskHide(Vec2(0, 0)) == 255 && w.SeesPaper(Vec2(0, 0)) && !w.SeesPaper(Vec2(30, 0)));
    const uint64_t mask = w.Mask();

    w.canvas.StartTransform();
    assert(w.canvas.IsTransformActive());
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.canvas.ConfirmTransform();
    QApplication::processEvents();
    assert(w.SeesPaper(Vec2(0, kShiftDown)) && !w.SeesPaper(Vec2(30, kShiftDown)));
    w.canvas.Undo();
    assert(w.Pixels() == pixels && w.Mask() == mask);

    w.Select(ToolId::Move);
    w.Drag({w.center, w.center + Vec2(0, kShiftDown)});
    assert(w.SeesPaper(Vec2(0, kShiftDown)) && !w.SeesPaper(Vec2(30, kShiftDown)));
    assert(w.MaskHide(Vec2(0, kShiftDown + 30)) == 255 && w.MaskHide(Vec2(0, -30)) == 0);
    w.canvas.Undo();
    assert(w.Pixels() == pixels && w.Mask() == mask);
}

// Teste 13 — com a máscara como alvo de pintura, a roda vira cinza: escolher na roda dá preto,
// branco ou cinza e pinta a máscara pelo valor; voltar aos pixels devolve a roda colorida.
void TestColorWheelGrayscaleOnMask() {
    std::cout << "[13] roda de cores em cinza ao pintar na mascara..." << std::endl;
    Window w;
    w.Line(-50, 0);
    ColorWheelWidget& wheel = *w.main.GetColorWheelWidget();
    wheel.SetColor(kInk);
    assert(!wheel.IsGrayscale());

    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), w.Active());
    QApplication::processEvents();
    assert(w.Active()->PaintsOnMask());
    assert(wheel.IsGrayscale());

    const ColorWheelGeometry::Layout layout = wheel.ShapeLayout();
    const QRectF& sv = layout.sv_rect;
    const auto click_wheel = [&](const QPointF& pos) {
        QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&wheel, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&wheel, &release);
        QApplication::processEvents();
    };
    const std::vector<Vec2> cross = {w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)};

    click_wheel(QPointF(sv.center().x(), sv.bottom()));   // base = preto: esconde
    assert(w.engine.ActiveColor() == kMaskBlack);
    w.Drag(cross);
    assert(w.MaskHide(Vec2(0, 0)) == 255);

    click_wheel(QPointF(sv.center().x(), sv.top()));      // topo = branco: revela
    assert(w.engine.ActiveColor() == kMaskWhite);
    w.Drag(cross);
    assert(w.MaskHide(Vec2(0, 0)) == 0);

    click_wheel(sv.center());                              // meio = cinza
    const Color32 middle = w.engine.ActiveColor();
    assert(middle.r == middle.g && middle.g == middle.b);
    assert(std::abs(static_cast<int>(middle.r) - 128) <= 2);

    w.MaskButton()->click();
    QApplication::processEvents();
    assert(!w.Active()->PaintsOnMask());
    assert(!wheel.IsGrayscale());
    assert(wheel.CurrentColor() == kInk && w.engine.ActiveColor() == kInk);   // a cor de pintar volta, no pincel também
}

// Teste 14 — balde de borda suave na máscara: branco revela também na borda, e cinza por cima do que
// estava todo escondido não deixa um contorno preto em volta.
void TestSoftBucketOnMask() {
    std::cout << "[14] balde de borda suave na mascara..." << std::endl;
    constexpr int kSide = Tile::SIZE;
    const std::vector<Vec2> outer = {Vec2(20.5, 20.5), Vec2(200.5, 20.5), Vec2(200.5, 200.5), Vec2(20.5, 200.5)};
    const std::vector<Vec2> inner = {Vec2(60.5, 60.5), Vec2(140.5, 60.5), Vec2(140.5, 140.5), Vec2(60.5, 140.5)};
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = canvas.GetLayer(0);
    assert(LayerMaskOps::Add(canvas, history, layer->Id()));
    layer->SetMaskPaintTarget(true);
    const auto hide = [&](int x, int y) { return static_cast<int>(layer->MaskGrid().GetPixel(x, y).a); };
    const auto near = [](int value, int wanted) { return std::abs(value - wanted) <= kHideTolerance; };

    assert(!BucketTool::FillShape(canvas, outer, kMaskBlack, /*antialias=*/true).IsEmpty());
    assert(hide(100, 100) == 255 && hide(10, 10) == 0 && near(hide(20, 100), 127));

    assert(!BucketTool::FillShape(canvas, inner, kMaskWhite, /*antialias=*/true).IsEmpty());
    assert(hide(100, 100) == 0 && hide(40, 100) == 255);
    assert(near(hide(60, 100), 127) && near(hide(140, 100), 127));

    assert(!BucketTool::FillShape(canvas, inner, kMaskBlack, /*antialias=*/true).IsEmpty());
    assert(!BucketTool::FillShape(canvas, outer, kMaskBlack, /*antialias=*/false).IsEmpty());
    assert(!BucketTool::FillShape(canvas, inner, kMaskGray, /*antialias=*/true).IsEmpty());
    assert(hide(100, 100) == kGrayHide && hide(40, 100) == 255);
    assert(near(hide(60, 100), (255 + kGrayHide) / 2));   // meio caminho entre os dois valores

    // Pela detecção de região (o clique do balde), com a borda suave ligada.
    BucketSettings soft;
    soft.antialias = true;
    assert(!BucketTool::Fill(canvas, 100, 100, kMaskWhite, soft).IsEmpty());
    assert(hide(100, 100) == 0);
}

// Teste 15 — máscara no Linework: criar troca a paleta para as ferramentas comuns, o pincel e o balde
// escondem sem tocar os traços, e mover e Ctrl+T levam a máscara junto num passo só.
void TestLineworkMaskUi() {
    std::cout << "[15] mascara em camada de Linework: paleta, pintar, mover e Ctrl+T..." << std::endl;
    constexpr int kShiftDown = 60;
    Window w;
    Layer* layer = w.Doc().AddLayer("Linhas", LayerType::VectorLinework).get();
    const int id = layer->Id();
    w.Doc().SetActiveLayerIndex(static_cast<size_t>(w.Doc().FindLayerIndexById(id)));
    LineworkStroke stroke;
    stroke.interpolation = LineworkInterpolation::Linear;
    for (double dx : {-60.0, 60.0}) {
        ControlNode node;
        node.position = w.center + Vec2(dx, 0);
        node.pressure = 1.0f;
        node.weight = 14.0f;
        node.color = kInk;
        stroke.nodes.push_back(node);
    }
    {
        DocumentTransaction tx(w.Doc(), *w.History(), "Linha");
        assert(tx.AddLineworkStroke(id, stroke) != kInvalidStrokeId);
        tx.Commit();
    }
    w.layers.RefreshList();
    QApplication::processEvents();
    assert(w.tools.IsVectorMode());

    LayerMaskActions::Add(w.layers, w.Doc(), w.History(), layer);
    QApplication::processEvents();
    assert(layer->PaintsOnMask() && !w.tools.IsVectorMode() && w.MaskButton() != nullptr);

    w.Select(ToolId::Pen);
    w.engine.SetActiveColor(kMaskBlack);
    const uint64_t pixels = w.Pixels();
    size_t steps = w.UndoSteps();
    w.Drag({w.center + Vec2(0, -40), w.center + Vec2(0, 0), w.center + Vec2(0, 40)});
    assert(w.Active() == layer && w.Pixels() == pixels && w.UndoSteps() == steps + 1);
    assert(w.MaskHide(Vec2(0, 0)) == 255 && w.MaskHide(Vec2(30, 0)) == 0);
    const uint64_t mask = w.Mask();
    const auto first_node = [&]() { return layer->Linework()->Strokes().front().nodes.front().position; };
    const Vec2 home = first_node();

    // Setas (dois toques), arraste com o Mover e Ctrl+T: nós e máscara descem juntos.
    const auto expect_moved = [&]() {
        assert(first_node().y > home.y + kShiftDown - 1 && first_node().y < home.y + kShiftDown + 1);
        assert(w.MaskHide(Vec2(0, kShiftDown)) == 255);
    };
    const auto expect_home = [&]() {
        assert(first_node().y == home.y && w.Mask() == mask && w.Pixels() == pixels);
    };
    steps = w.UndoSteps();
    w.canvas.MoveActiveLayer(0, kShiftDown / 2);
    w.canvas.MoveActiveLayer(0, kShiftDown / 2);
    expect_moved();
    assert(w.UndoSteps() == steps + 1);   // toques seguidos são um passo só
    w.canvas.Undo();
    expect_home();
    w.canvas.Redo();
    expect_moved();
    w.canvas.Undo();

    w.Select(ToolId::Move);
    w.Drag({w.center, w.center + Vec2(0, 20), w.center + Vec2(0, kShiftDown)});
    expect_moved();
    w.canvas.Undo();
    expect_home();

    w.canvas.StartTransform();
    assert(w.canvas.IsTransformActive());
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.canvas.CancelTransform();
    expect_home();
    steps = w.UndoSteps();
    w.canvas.StartTransform();
    CanvasKeyHandler::Nudge(w.canvas, 0, kShiftDown);
    w.canvas.ConfirmTransform();
    QApplication::processEvents();
    expect_moved();
    assert(w.UndoSteps() == steps + 1);
    w.canvas.Undo();
    expect_home();

    // De volta aos traços pelo botão da linha: as ferramentas de vetor voltam.
    w.MaskButton()->click();
    QApplication::processEvents();
    assert(!layer->PaintsOnMask() && w.tools.IsVectorMode());
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestPaintOnMask();
    TestMoveCarriesMask();
    TestSymmetryAndApply();
    TestMaskValueFollowsColor();
    TestTransformCarriesMask();
    TestTransformKeepsItsLayer();
    TestMaskIsVisible();
    TestChipAndActions();
    TestToolsWriteOnMask();
    TestTintChoiceIsRemembered();
    TestTransformPreviewIsMasked();
    TestFolderMask();
    TestColorWheelGrayscaleOnMask();
    TestSoftBucketOnMask();
    TestLineworkMaskUi();

    std::cout << "[PASS] LayerMaskUi: all 15 checks passed." << std::endl;
    return 0;
}
