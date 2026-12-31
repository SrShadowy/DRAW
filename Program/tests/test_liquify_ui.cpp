// F22b — a ferramenta Liquify na StartMain real, por eventos de mouse: a sessão abre no primeiro
// gesto e mostra a prévia na camada, Enter aplica como UM passo de desfazer, Esc cancela, Ctrl+Z
// volta um gesto, trocar de ferramenta aplica, outra edição com a sessão aberta entra depois dela
// no histórico, seleção e travas são respeitadas, a sala do coop trava a ferramenta, e o painel
// (modo, força, botões) comanda o canvas. Os pixels da janela são os do núcleo para o mesmo gesto.
// F22c — com uma pasta ativa ou várias camadas marcadas no painel, todas deformam juntas com o
// mesmo campo e um passo de desfazer; bloqueada e Linework ficam de fora, oculta no grupo vai junto.
// F22d — numa sala do Draw Coop cada gesto é aplicado ao soltar e vai para a sala como um gesto só.
#include "../src/net/coop_plane.hpp"
#include "../src/core/liquify/liquify_session.hpp"
#include "../src/ui/canvas/canvas_liquify_handler.hpp"
#include "../src/ui/canvas/canvas_selection_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/shortcuts/shortcut_actions.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QStandardPaths>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <iostream>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 900;
constexpr int kTestWindowHeight = 700;
constexpr int kBlockHalf = 130;       // meio lado do bloco pintado em volta do centro
constexpr int kStripePeriod = 12;
constexpr int kStripeAlpha = 110;
constexpr double kBrushSizePx = 120;

constexpr int kWaitLimitMs = 10000;

template <typename Condition>
void WaitUntil(Condition&& condition) {
    QElapsedTimer clock;
    clock.start();
    while (!condition() && clock.elapsed() < kWaitLimitMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

// Chama `on_changed(x, y, a, b)` para cada pixel do canvas em que as duas grades diferem e devolve
// quantos são. Ladrilho a ladrilho (ladrilho ausente = transparente), sem busca por pixel.
template <typename Fn>
size_t ForEachChangedPixel(const SparseGrid& first, const SparseGrid& second, int width, int height,
                           Fn&& on_changed) {
    static const Tile kEmpty;
    size_t changed = 0;
    for (int ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < width; ++tx) {
            const Tile* a = first.GetTile(tx, ty);
            const Tile* b = second.GetTile(tx, ty);
            if (a == b) {
                continue;
            }
            const Color32* pa = (a ? a : &kEmpty)->Data();
            const Color32* pb = (b ? b : &kEmpty)->Data();
            const int cols = std::min(Tile::SIZE, width - tx * Tile::SIZE);
            const int rows = std::min(Tile::SIZE, height - ty * Tile::SIZE);
            for (int y = 0; y < rows; ++y) {
                for (int x = 0; x < cols; ++x) {
                    const size_t at = static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x);
                    if (pa[at] != pb[at]) {
                        ++changed;
                        on_changed(tx * Tile::SIZE + x, ty * Tile::SIZE + y, pa[at], pb[at]);
                    }
                }
            }
        }
    }
    return changed;
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    QPoint center;
    Layer* layer = nullptr;

    Window() : canvas(*InitWindow(main).GetCanvasWidget()), panel(*main.GetToolPanelWidget()) {
        canvas.ZoomReset();   // 100%, sem giro: px de tela e de canvas diferem só por um deslocamento
        QApplication::processEvents();
        center = canvas.rect().center();
        layer = canvas.GetCanvas()->ActiveLayer();
        assert(layer && LiquifySession::Accepts(*canvas.GetCanvas(), layer));
        PaintBlock();
        Select(ToolId::Liquify);
    }

    ~Window() {
        Select(ToolId::Pen);   // a ferramenta ativa é lembrada entre execuções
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

    // Bloco com faixas meio transparentes em volta do centro da tela, direto na camada. O alfa é o
    // mesmo para qualquer `seed`; a cor muda.
    void PaintBlock() { PaintBlockOn(*layer, 0); }
    void PaintBlockOn(Layer& target, int seed) {
        const Vec2 middle = ToCanvas(center);
        const int cx = static_cast<int>(middle.x);
        const int cy = static_cast<int>(middle.y);
        for (int y = cy - kBlockHalf; y < cy + kBlockHalf; ++y) {
            for (int x = cx - kBlockHalf; x < cx + kBlockHalf; ++x) {
                const uint8_t alpha = ((x / kStripePeriod) % 2 == 0) ? 255 : static_cast<uint8_t>(kStripeAlpha);
                target.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x * 3 + seed), static_cast<uint8_t>(y * 5),
                                                     static_cast<uint8_t>(x + y + seed), alpha));
            }
        }
        target.BumpRevision();
        canvas.RecompositeAll();
    }

    void Activate(const Layer* target) {
        Canvas& doc = *canvas.GetCanvas();
        doc.SetActiveLayerIndex(static_cast<size_t>(doc.FindLayerIndexById(target->Id())));
    }

    // As camadas marcadas no painel de camadas (o canvas lê por aqui, F39a).
    void MarkInPanel(std::vector<int> ids) {
        CanvasSelectionHandler::SetLayerSelectionProvider(canvas, [ids]() { return ids; });
    }

    // Escolher a ferramenta recarrega o tamanho gravado, que outro teste rodando ao mesmo tempo
    // pode ter mudado: o tamanho do liquify é fixado direto no motor.
    void Select(ToolId id) {
        panel.SelectTool(id);
        QApplication::processEvents();
        if (id == ToolId::Liquify) {
            BrushParams params = main.GetBrushEngine().Params();
            params.size = kBrushSizePx;
            main.GetBrushEngine().SetParams(params);
        }
    }

    void Mouse(QEvent::Type type, QPoint at) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, QPointF(at), QPointF(at), Qt::LeftButton, held, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    // Aperta no primeiro ponto, passa pelos do meio e solta no último (px de tela do canvas).
    void Drag(std::initializer_list<QPoint> path) {
        size_t i = 0;
        for (const QPoint& at : path) {
            Mouse(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, at);
            if (i + 1 == path.size()) {
                Mouse(QEvent::MouseButtonRelease, at);
            }
            ++i;
        }
    }

    void Key(int key) {
        QKeyEvent ev(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &ev);
    }

    void ChooseMode(LiquifyMode mode) {
        QComboBox* combo = panel.LiquifyOptions().mode;
        const int index = combo->findData(static_cast<int>(mode));
        assert(index >= 0);
        combo->setCurrentIndex(index);
        QApplication::processEvents();
    }

    [[nodiscard]] Vec2 ToCanvas(QPoint screen) const { return canvas.MapScreenToCanvas(screen); }
    [[nodiscard]] bool SessionOpen() const { return CanvasLiquifyHandler::IsSessionOpen(canvas); }
    [[nodiscard]] size_t UndoSteps() { return canvas.History().UndoSteps(); }
    uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }
};

// Os dois lados do gesto usado em quase todos os testes.
QPoint From(const Window& w) { return w.center + QPoint(-40, -10); }
QPoint Middle(const Window& w) { return w.center + QPoint(10, 5); }
QPoint To(const Window& w) { return w.center + QPoint(60, 25); }

// O mesmo gesto From → Middle → To feito direto no núcleo sobre uma cópia de `grid`.
SparseGrid CoreGesture(const Window& w, const SparseGrid& grid) {
    Canvas twin(w.canvas.GetCanvas()->Width(), w.canvas.GetCanvas()->Height(), 72);
    Layer* twin_layer = twin.AddLayer("Cópia").get();
    twin_layer->Grid() = grid;
    LiquifyBrush brush = CanvasLiquifyHandler::Brush(w.canvas);
    brush.size_px = kBrushSizePx;
    LiquifySession core;
    const bool opened = core.Begin(twin, {twin_layer->Id()});
    assert(opened);
    core.Press(twin, brush, w.ToCanvas(From(w)), 1);
    core.Move(twin, brush, w.ToCanvas(Middle(w)), 1);
    core.Move(twin, brush, w.ToCanvas(To(w)), 1);
    core.Release();
    return twin_layer->Grid();
}

bool SameGrid(const Window& w, const SparseGrid& a, const SparseGrid& b) {
    return ForEachChangedPixel(a, b, w.canvas.GetCanvas()->Width(), w.canvas.GetCanvas()->Height(),
                               [](int, int, Color32, Color32) {}) == 0;
}

void TestToolAndPanel() {
    std::cout << "[1] ferramenta: categoria, atalho, seção do painel e só o tamanho do pincel..." << std::endl;
    assert(GetToolCategory(ToolId::Liquify) == ToolCategory::Deform);
    assert(ParseToolCategoryStorageId(ToolCategoryStorageId(ToolCategory::Deform)) == ToolCategory::Deform);
    assert(ToolOfShortcutAction(ShortcutAction::ToolLiquify) == ToolId::Liquify);

    Window w;
    assert(w.canvas.ActiveToolId() == ToolId::Liquify);
    assert(!w.panel.LiquifyOptions().container->isHidden());
    assert(w.panel.IsToolPanelRowVisible(BrushParamId::Size));
    assert(!w.panel.IsToolPanelRowVisible(BrushParamId::Density));

    // O painel comanda o pincel do canvas.
    w.ChooseMode(LiquifyMode::Bloat);
    w.panel.LiquifyOptions().strength->setValue(80);
    w.panel.LiquifyOptions().hardness->setValue(25);
    QApplication::processEvents();
    const LiquifyBrush& brush = CanvasLiquifyHandler::Brush(w.canvas);
    assert(brush.mode == LiquifyMode::Bloat && std::abs(brush.strength - 0.8) < 1e-9 &&
           std::abs(brush.hardness - 0.25) < 1e-9);

    w.Select(ToolId::Pen);
    assert(w.panel.LiquifyOptions().container->isHidden());
}

void TestApplyIsOneStep() {
    std::cout << "[2] prévia na camada, Enter aplica como um passo; pixels iguais aos do núcleo..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();

    // O mesmo gesto direto no núcleo, numa cópia da camada.
    const SparseGrid expected = CoreGesture(w, w.layer->Grid());

    w.Drag({From(w), Middle(w), To(w)});
    assert(w.SessionOpen() && w.Hash() != original);
    assert(w.UndoSteps() == steps);   // prévia: nada no histórico ainda
    assert(CanvasLiquifyHandler::Brush(w.canvas).size_px == kBrushSizePx);
    assert(SameGrid(w, w.layer->Grid(), expected));

    w.Drag({To(w), From(w)});   // segundo gesto na mesma sessão
    const uint64_t warped = w.Hash();
    w.Key(Qt::Key_Return);
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 1 && w.Hash() == warped);
    w.canvas.Undo();
    assert(w.Hash() == original && w.UndoSteps() == steps);
    w.canvas.Redo();
    assert(w.Hash() == warped);
}

void TestCancelAndGestureUndo() {
    std::cout << "[3] Esc cancela; Ctrl+Z volta um gesto da sessão..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();

    w.Drag({From(w), Middle(w), To(w)});
    const uint64_t one_gesture = w.Hash();
    assert(one_gesture != original);
    w.Key(Qt::Key_Escape);
    assert(!w.SessionOpen() && w.Hash() == original && w.UndoSteps() == steps);

    w.Drag({From(w), Middle(w), To(w)});
    assert(w.Hash() == one_gesture);   // o mesmo gesto, os mesmos pixels
    w.Drag({To(w), w.center + QPoint(0, 90)});
    assert(w.Hash() != one_gesture);
    w.canvas.Undo();
    assert(w.SessionOpen() && w.Hash() == one_gesture && w.UndoSteps() == steps);
    w.canvas.Undo();
    assert(w.SessionOpen() && w.Hash() == original);
    // Sem gesto para voltar: a sessão fecha sem deixar passo e o desfazer segue para o documento.
    w.canvas.Undo();
    assert(!w.SessionOpen() && w.Hash() == original && w.UndoSteps() <= steps);
}

void TestLeavingAppliesAndOrder() {
    std::cout << "[4] trocar de ferramenta aplica; outra edição com a sessão aberta entra depois..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();

    w.Drag({From(w), Middle(w), To(w)});
    const uint64_t warped = w.Hash();
    w.Select(ToolId::Pen);
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 1 && w.Hash() == warped);
    w.canvas.Undo();
    assert(w.Hash() == original);

    // Selecionar tudo com a sessão aberta: o liquify vira o passo dele ANTES do passo da seleção.
    w.Select(ToolId::Liquify);
    w.Drag({From(w), Middle(w), To(w)});
    assert(w.SessionOpen() && w.Hash() == warped);
    w.canvas.SelectAll();
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 2 && w.Hash() == warped);
    w.canvas.Undo();   // a seleção
    assert(w.Hash() == warped && !w.canvas.GetCanvas()->GetSelection().HasSelection());
    w.canvas.Undo();   // o liquify
    assert(w.Hash() == original && w.UndoSteps() == steps);
}

void TestSelectionAndLocks() {
    std::cout << "[5] seleção, camada bloqueada e transparência bloqueada..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const SparseGrid before = w.layer->Grid();
    const int width = w.canvas.GetCanvas()->Width();
    const int height = w.canvas.GetCanvas()->Height();

    // Só a metade esquerda do bloco está selecionada: a direita não pode mudar.
    const Vec2 middle = w.ToCanvas(w.center);
    const RectI selected(0, 0, static_cast<int32_t>(middle.x), height);
    w.canvas.GetCanvas()->GetSelection().SelectRect(selected);
    w.Drag({From(w), Middle(w), To(w)});
    const SparseGrid& live = w.layer->Grid();
    const size_t moved = ForEachChangedPixel(live, before, width, height, [&](int x, int y, Color32, Color32) {
        assert(selected.Contains(x, y));
    });
    assert(moved > 0);
    w.Key(Qt::Key_Escape);
    w.canvas.GetCanvas()->GetSelection().Clear();
    assert(w.Hash() == original);

    // Transparência bloqueada: o alfa não muda.
    w.layer->SetLockTransparency(true);
    w.Drag({From(w), Middle(w), To(w)});
    assert(w.Hash() != original);
    ForEachChangedPixel(live, before, width, height, [](int, int, Color32 now, Color32 then) {
        assert(now.a == then.a);
    });
    w.Key(Qt::Key_Escape);
    w.layer->SetLockTransparency(false);

    // Camada bloqueada: a ferramenta não abre sessão.
    w.layer->SetLocked(true);
    w.Drag({From(w), Middle(w), To(w)});
    assert(!w.SessionOpen() && w.Hash() == original);
    w.layer->SetLocked(false);
}

void TestPanelButtons() {
    std::cout << "[6] botões do painel: restaurar tudo, cancelar e aplicar; inflar age no clique..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();
    const ToolPanelSections::LiquifyControls& controls = w.panel.LiquifyOptions();

    w.Drag({From(w), Middle(w), To(w)});
    assert(w.Hash() != original);
    controls.restore->click();
    assert(w.SessionOpen() && w.Hash() == original);
    controls.cancel->click();
    assert(!w.SessionOpen() && w.UndoSteps() == steps);

    w.ChooseMode(LiquifyMode::Bloat);
    w.Drag({w.center});   // clique sem arrastar: inflar não precisa de movimento
    assert(w.SessionOpen() && w.Hash() != original);
    controls.apply->click();
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 1);
    w.canvas.Undo();
    assert(w.Hash() == original);
}

void TestManyLayers() {
    std::cout << "[7] pasta ativa, camadas marcadas e \"todas as visíveis\": juntas, um passo de desfazer..." << std::endl;
    Window w;
    Canvas& doc = *w.canvas.GetCanvas();
    // Pasta G { A, B, oculta H, bloqueada K, Linework V }; a camada da janela fica de fora.
    Layer* group = doc.AddFolder("G").get();
    Layer* a = doc.AddLayer("A").get();
    Layer* b = doc.AddLayer("B").get();
    Layer* hidden = doc.AddLayer("H").get();
    Layer* locked = doc.AddLayer("K").get();
    Layer* vector = doc.AddLayer("V", LayerType::VectorLinework).get();
    int seed = 40;
    for (Layer* inside : {a, b, hidden, locked, vector}) {
        inside->SetParentFolderId(group->Id());
        if (inside != vector) {
            w.PaintBlockOn(*inside, seed);
            seed += 40;
        }
    }
    hidden->SetVisible(false);
    locked->SetLocked(true);
    w.canvas.RecompositeAll();
    w.MarkInPanel({});

    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();
    const SparseGrid outside_before = w.layer->Grid();
    const SparseGrid locked_before = locked->Grid();
    const SparseGrid expected_a = CoreGesture(w, a->Grid());
    const SparseGrid expected_b = CoreGesture(w, b->Grid());
    const SparseGrid expected_hidden = CoreGesture(w, hidden->Grid());

    // Pasta ativa: o gesto alcança tudo o que está dentro e pode ser deformado.
    w.Activate(group);
    w.Drag({From(w), Middle(w), To(w)});
    assert(w.SessionOpen() && w.UndoSteps() == steps);
    const std::vector<int> in_session = CanvasLiquifyHandler::Session(w.canvas).LayerIds();
    assert((in_session == std::vector<int>{a->Id(), b->Id(), hidden->Id()}));
    // Cada camada sai igual a ela deformada sozinha no núcleo: o mesmo campo para todas.
    assert(SameGrid(w, a->Grid(), expected_a) && SameGrid(w, b->Grid(), expected_b));
    assert(SameGrid(w, hidden->Grid(), expected_hidden));
    assert(SameGrid(w, w.layer->Grid(), outside_before) && SameGrid(w, locked->Grid(), locked_before));
    assert(vector->Grid().ActiveTileCount() == 0);

    const uint64_t warped = w.Hash();
    w.Key(Qt::Key_Return);
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 1);   // um passo para as três camadas
    w.canvas.Undo();
    assert(w.Hash() == original && w.UndoSteps() == steps);
    w.canvas.Redo();
    assert(w.Hash() == warped);
    w.canvas.Undo();

    // Camada de fora ativa + A marcada no painel: as duas, e só elas.
    const SparseGrid expected_outside = CoreGesture(w, w.layer->Grid());
    const SparseGrid b_before = b->Grid();
    w.Activate(w.layer);
    w.MarkInPanel({a->Id()});
    w.Drag({From(w), Middle(w), To(w)});
    assert(SameGrid(w, w.layer->Grid(), expected_outside) && SameGrid(w, a->Grid(), expected_a));
    assert(SameGrid(w, b->Grid(), b_before));
    // Gesto com outras camadas: a sessão anterior é aplicada e outra abre.
    w.MarkInPanel({});
    w.Drag({To(w), From(w)});
    assert(w.SessionOpen() && w.UndoSteps() == steps + 1);
    assert((CanvasLiquifyHandler::Session(w.canvas).LayerIds() == std::vector<int>{w.layer->Id()}));
    assert(SameGrid(w, a->Grid(), expected_a) && SameGrid(w, b->Grid(), b_before));
    w.Key(Qt::Key_Escape);
    w.canvas.Undo();
    assert(w.Hash() == original);

    // "Todas as visíveis" no painel: tudo o que aparece deforma junto, seja qual for a ativa. A
    // oculta, a bloqueada e a Linework ficam de fora.
    QComboBox* targets = w.panel.LiquifyOptions().targets;
    targets->setCurrentIndex(targets->findData(static_cast<int>(LiquifyTargets::Visible)));
    QApplication::processEvents();
    assert(CanvasLiquifyHandler::Targets(w.canvas) == LiquifyTargets::Visible);
    const SparseGrid hidden_before = hidden->Grid();
    w.Activate(b);
    w.Drag({From(w), Middle(w), To(w)});
    assert((CanvasLiquifyHandler::Session(w.canvas).LayerIds() ==
            std::vector<int>{w.layer->Id(), a->Id(), b->Id()}));
    assert(SameGrid(w, w.layer->Grid(), expected_outside) && SameGrid(w, a->Grid(), expected_a) &&
           SameGrid(w, b->Grid(), expected_b));
    assert(SameGrid(w, hidden->Grid(), hidden_before) && SameGrid(w, locked->Grid(), locked_before));
    w.Key(Qt::Key_Return);
    assert(!w.SessionOpen() && w.UndoSteps() == steps + 1);   // um passo para as três
    w.canvas.Undo();
    assert(w.Hash() == original && w.UndoSteps() == steps);
    targets->setCurrentIndex(targets->findData(static_cast<int>(LiquifyTargets::Selected)));
    QApplication::processEvents();
    assert(CanvasLiquifyHandler::Targets(w.canvas) == LiquifyTargets::Selected);

    // Linework ativa: a ferramenta não age.
    w.Activate(vector);
    w.Drag({From(w), Middle(w), To(w)});
    assert(!w.SessionOpen() && w.Hash() == original && w.UndoSteps() == steps);
    w.Activate(w.layer);
}

// Sala de mentira: os ganchos que o CoopController instala, anotando o que o canvas manda.
struct FakeRoom {
    struct Sent {
        int layer_id = 0;
        size_t tiles = 0;
        bool join_previous = false;
    };
    std::vector<Sent> sent;
    std::vector<QString> blocked;
    int forbidden_layer = -1;
    int undo_requests = 0;

    void Install(CanvasWidget& canvas) {
        CanvasWidget::CoopEditHooks hooks;
        hooks.in_session = []() { return true; };
        hooks.allow_stroke = [this](int layer_id) { return layer_id != forbidden_layer; };
        hooks.blocks_edit = [this](const QString& what) {
            blocked.push_back(what);
            return true;
        };
        hooks.submit_delta = [this](int layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                                    const std::unordered_map<uint64_t, TilePtr>&, bool join_previous) {
            sent.push_back(Sent{layer_id, tiles.size(), join_previous});
        };
        hooks.request_undo = [this]() { ++undo_requests; };
        canvas.SetCoopEditHooks(hooks);
    }
};

void TestRoom() {
    std::cout << "[8] sala do Draw Coop: o gesto vale ao soltar e vai como um gesto só..." << std::endl;
    Window w;
    Canvas& doc = *w.canvas.GetCanvas();
    Layer* other = doc.AddLayer("A").get();
    w.PaintBlockOn(*other, 60);
    w.Activate(w.layer);
    w.MarkInPanel({});
    FakeRoom room;
    room.Install(w.canvas);
    const uint64_t original = w.Hash();

    // Uma camada: ao soltar a sessão fecha e os ladrilhos mudados vão para a sala.
    w.Drag({From(w), Middle(w), To(w)});
    assert(!w.SessionOpen() && w.Hash() != original);
    assert(room.sent.size() == 1 && room.sent[0].layer_id == w.layer->Id() && room.sent[0].tiles > 0 &&
           !room.sent[0].join_previous);
    w.canvas.Undo();   // sem sessão aberta, o desfazer é o da sala
    assert(room.undo_requests == 1);

    // Duas camadas: um delta por camada, o segundo no mesmo gesto do primeiro.
    w.MarkInPanel({other->Id()});
    w.Drag({To(w), From(w)});
    assert(room.sent.size() == 3 && !room.sent[1].join_previous && room.sent[2].join_previous);
    assert(room.sent[1].layer_id != room.sent[2].layer_id);

    // Camada de outro participante: o gesto não começa.
    const uint64_t settled = w.Hash();
    room.forbidden_layer = other->Id();
    w.Drag({From(w), Middle(w), To(w)});
    assert(room.sent.size() == 3 && !w.SessionOpen() && w.Hash() == settled);
    room.forbidden_layer = -1;
    w.MarkInPanel({});

    std::vector<std::pair<int32_t, int32_t>> all_tiles;
    for (int ty = 0; ty * Tile::SIZE < doc.Height(); ++ty) {
        for (int tx = 0; tx * Tile::SIZE < doc.Width(); ++tx) {
            all_tiles.emplace_back(tx, ty);
        }
    }

    // Convidado: a sala regrava o oficial no meio do gesto (confirmação do gesto anterior) e a
    // prévia é refeita.
    const SparseGrid official = w.layer->Grid();
    w.Mouse(QEvent::MouseButtonPress, From(w));
    w.Mouse(QEvent::MouseMove, Middle(w));
    const uint64_t preview = w.Hash();
    assert(w.SessionOpen() && preview != settled);
    w.layer->Grid() = official;
    assert(w.Hash() == settled);
    CanvasLiquifyHandler::RoomChangedTiles(w.canvas, w.layer->Id(), all_tiles, /*authority=*/false);
    assert(w.SessionOpen() && w.Hash() == preview);
    w.Mouse(QEvent::MouseMove, To(w));
    w.Mouse(QEvent::MouseButtonRelease, To(w));
    assert(!w.SessionOpen() && room.sent.size() == 4);

    // Anfitrião: edição de outro participante em outra camada não mexe no gesto; na camada do
    // gesto, ele é aplicado ali mesmo.
    w.Mouse(QEvent::MouseButtonPress, To(w));
    w.Mouse(QEvent::MouseMove, Middle(w));
    CanvasLiquifyHandler::RoomChangedTiles(w.canvas, other->Id(), all_tiles, /*authority=*/true);
    assert(w.SessionOpen() && room.sent.size() == 4);
    CanvasLiquifyHandler::RoomChangedTiles(w.canvas, w.layer->Id(), all_tiles, /*authority=*/true);
    assert(!w.SessionOpen() && room.sent.size() == 5);
    w.Mouse(QEvent::MouseButtonRelease, Middle(w));
    assert(room.sent.size() == 5);

    // Camada com máscara (F25): ela deforma junto e vai no plano dela, no mesmo gesto dos pixels.
    w.layer->EnableMask(true);
    const Color32 hidden(0, 0, 0, 255);
    for (int y = 0; y < doc.Height() / 2; ++y) {
        for (int x = 0; x < doc.Width(); ++x) {
            w.layer->MaskGrid().SetPixel(x, y, hidden);
        }
    }
    w.Drag({From(w), Middle(w), To(w)});
    assert(room.sent.size() == 7 && !room.sent[5].join_previous && room.sent[6].join_previous);
    assert(room.sent[5].layer_id == w.layer->Id() && room.sent[6].layer_id == Coop::MaskPlaneOf(w.layer->Id()));
    assert(room.blocked.empty());

    // A máscara é tirada por outro no meio do gesto: só os pixels vão, e não sobra ladrilho dela.
    w.Mouse(QEvent::MouseButtonPress, From(w));
    w.Mouse(QEvent::MouseMove, Middle(w));
    w.layer->EnableMask(false);
    w.layer->MaskGrid().Clear();
    w.Mouse(QEvent::MouseMove, To(w));
    w.Mouse(QEvent::MouseButtonRelease, To(w));
    assert(room.sent.size() == 8 && room.sent[7].layer_id == w.layer->Id());
    assert(w.layer->MaskGrid().ActiveTileCount() == 0);
    w.canvas.SetCoopEditHooks({});
}

void TestMomentumAndAdjust() {
    std::cout << "[9] cristais, borda, distorção, inércia e ajustar pelo painel..." << std::endl;
    Window w;
    const uint64_t original = w.Hash();
    const size_t steps = w.UndoSteps();
    const ToolPanelSections::LiquifyControls& controls = w.panel.LiquifyOptions();
    controls.distortion->setValue(40);
    controls.momentum->setValue(50);
    w.ChooseMode(LiquifyMode::Crystals);
    const LiquifyBrush& brush = CanvasLiquifyHandler::Brush(w.canvas);
    assert(brush.mode == LiquifyMode::Crystals && std::abs(brush.distortion - 0.4) < 1e-9 &&
           std::abs(brush.momentum - 0.5) < 1e-9);
    assert(controls.distortion_value->text() == "40" && !controls.adjust->isEnabled());

    // Soltar deixa o gesto agindo; ele para sozinho e só então o ajuste fica disponível.
    const LiquifySession& session = CanvasLiquifyHandler::Session(w.canvas);
    w.Drag({From(w), To(w)});
    assert(session.IsCoasting() && !controls.adjust->isEnabled());
    const uint64_t released = w.Hash();
    w.Mouse(QEvent::MouseMove, From(w));   // o ponteiro passeando não puxa o gesto
    assert(w.Hash() == released);
    WaitUntil([&]() { return !session.InGesture(); });
    assert(!session.InGesture() && w.SessionOpen() && w.Hash() != released && session.GestureCount() == 1);
    assert(controls.adjust->isEnabled() && controls.adjust->value() == 100);

    const uint64_t full = w.Hash();
    controls.adjust->setValue(0);
    assert(w.Hash() == original && controls.adjust->isEnabled());
    controls.adjust->setValue(50);
    const uint64_t half = w.Hash();
    assert(half != full && half != original && controls.adjust_value->text() == "50");
    w.canvas.Undo();
    assert(w.Hash() == full && controls.adjust->value() == 100);
    controls.adjust->setValue(50);
    assert(w.Hash() == half);

    // Soltar outro botão no meio da inércia não a recomeça: os pixels são os do gesto sem ele.
    const auto coast_to_end = [&](bool release_other_button) {
        w.Drag({To(w), From(w)});
        const uint64_t at_release = w.Hash();
        WaitUntil([&]() { return w.Hash() != at_release; });
        assert(session.IsCoasting());
        if (release_other_button) {
            QMouseEvent ev(QEvent::MouseButtonRelease, QPointF(From(w)), QPointF(From(w)), Qt::MiddleButton,
                           Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&w.canvas, &ev);
            assert(session.IsCoasting());
        }
        WaitUntil([&]() { return !session.InGesture(); });
        const uint64_t ended = w.Hash();
        w.canvas.Undo();
        assert(w.Hash() == half);
        return ended;
    };
    const uint64_t undisturbed = coast_to_end(false);
    assert(coast_to_end(true) == undisturbed);

    // Outro gesto no meio da inércia a interrompe e vira um gesto à parte; Ctrl+Z também a para.
    w.Drag({To(w), From(w)});
    assert(session.IsCoasting() && controls.adjust->value() == 100);
    w.Drag({From(w), Middle(w)});
    assert(session.IsCoasting() && session.GestureCount() == 4);
    w.canvas.Undo();
    assert(!session.InGesture() && session.GestureCount() == 3);
    w.canvas.Undo();
    assert(w.Hash() == half);

    // Enter com a inércia agindo aplica o que está na tela.
    w.Drag({To(w), From(w)});
    const uint64_t applied = w.Hash();
    w.Key(Qt::Key_Return);
    assert(!w.SessionOpen() && w.Hash() == applied && w.UndoSteps() == steps + 1);
    assert(!controls.adjust->isEnabled());
    w.canvas.Undo();
    assert(w.Hash() == original);

    // Na sala o gesto vai uma vez só, quando a inércia termina, e não há o que ajustar.
    FakeRoom room;
    room.Install(w.canvas);
    w.Drag({From(w), To(w)});
    assert(session.IsCoasting() && room.sent.empty());
    WaitUntil([&]() { return !w.SessionOpen(); });
    assert(!w.SessionOpen() && room.sent.size() == 1 && !controls.adjust->isEnabled());
    w.canvas.SetCoopEditHooks({});
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestToolAndPanel();
    TestApplyIsOneStep();
    TestCancelAndGestureUndo();
    TestLeavingAppliesAndOrder();
    TestSelectionAndLocks();
    TestPanelButtons();
    TestManyLayers();
    TestRoom();
    TestMomentumAndAdjust();

    std::cout << "[PASS] LiquifyUi: all 9 checks passed." << std::endl;
    return 0;
}
