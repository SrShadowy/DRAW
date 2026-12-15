// F25 — máscara de camada na StartMain real, por eventos: criar pelo painel, pintar nela com o
// pincel (esconde) e com a borracha (devolve) sem tocar os pixels, alternar o alvo pelo botão da
// linha, mover a camada e desfazer levando a máscara junto, simetria na máscara e aplicar.
#include "../src/core/layers/layer_mask.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/canvas/canvas_symmetry_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/layers/layer_mask_actions.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QStandardPaths>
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

    std::cout << "[PASS] LayerMaskUi: all 6 checks passed." << std::endl;
    return 0;
}
