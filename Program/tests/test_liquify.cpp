// F22a — núcleo do liquify (sem tela): campo de deslocamento, pincel, reamostragem e a sessão
// (prévia nas camadas, aplicar/cancelar, um passo de desfazer para todas as camadas).
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/effects/wet_paint.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/layers/layer_tree.hpp"
#include "../src/core/liquify/liquify_session.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

using namespace Draw;

namespace {

// Canvas que não fecha em ladrilhos inteiros, para a borda também entrar na conta.
constexpr int kWidth = 600;
constexpr int kHeight = 500;
constexpr int kBlockX0 = 120;
constexpr int kBlockY0 = 90;
constexpr int kBlockX1 = 420;
constexpr int kBlockY1 = 380;
constexpr int kStripePeriod = 16;   // a cada tantos px, uma faixa meio transparente
constexpr int kStripeAlpha = 90;
const Vec2 kGestureFrom(200, 200);
const Vec2 kGestureTo(290, 240);

// Bloco colorido com faixas meio transparentes: qualquer deslocamento muda pixels e alfa.
void PaintBlock(Layer& layer, int seed) {
    for (int y = kBlockY0; y < kBlockY1; ++y) {
        for (int x = kBlockX0; x < kBlockX1; ++x) {
            const uint8_t alpha = ((x / kStripePeriod) % 2 == 0) ? 255 : static_cast<uint8_t>(kStripeAlpha);
            layer.Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x * 7 + seed), static_cast<uint8_t>(y * 5),
                                                static_cast<uint8_t>(x + y + seed), alpha));
        }
    }
}

uint64_t HashGrid(const SparseGrid& grid) {
    uint64_t h = TestHash::kFnvOffset;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const Color32 c = grid.GetPixel(x, y);
            TestHash::Mix(h, (uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a);
        }
    }
    return h;
}

struct Doc {
    Canvas canvas{kWidth, kHeight, 72};
    HistoryManager history;
    Layer* layer = nullptr;

    Doc() {
        layer = canvas.AddLayer("Tinta").get();
        PaintBlock(*layer, 0);
    }
    [[nodiscard]] uint64_t Hash() const { return TestHash::HashCanvasPixels(canvas); }
    [[nodiscard]] std::vector<int> Ids() const { return {layer->Id()}; }
};

LiquifyBrush BrushOf(LiquifyMode mode, double size = 140, double strength = 1) {
    LiquifyBrush brush;
    brush.mode = mode;
    brush.size_px = size;
    brush.strength = strength;
    return brush;
}

// Um gesto inteiro: aperta em `from`, arrasta até `to` e solta.
void Gesture(LiquifySession& session, Canvas& canvas, const LiquifyBrush& brush, Vec2 from, Vec2 to) {
    session.Press(canvas, brush, from, 1);
    session.Move(canvas, brush, (from + to) / 2, 1);
    session.Move(canvas, brush, to, 1);
    session.Release();
}

void TestField() {
    std::cout << "[1] campo: ida e volta, bloco zero some, cópia não enxerga a escrita seguinte\n";
    LiquifyField field;
    assert(field.IsZero());
    // Região que atravessa seis blocos (três colunas, duas linhas), com nós negativos.
    const RectI region(-3, -2, 70, 5);
    LiquifyNodeBlock block;
    field.Gather(region, block);
    for (int gy = region.y0; gy < region.y1; ++gy) {
        for (int gx = region.x0; gx < region.x1; ++gx) {
            block.dx[block.Index(gx, gy)] = static_cast<float>(gx);
            block.dy[block.Index(gx, gy)] = static_cast<float>(gy * 2);
        }
    }
    field.Scatter(block, region);
    assert(field.TileCount() == 6);

    const LiquifyField copy = field;
    LiquifyNodeBlock read;
    field.Gather(region.Expanded(1), read);
    assert(read.dx[read.Index(69, 4)] == 69 && read.dy[read.Index(-3, -2)] == -4);
    assert(read.dx[read.Index(-4, -3)] == 0);   // fora do que foi escrito

    LiquifyNodeBlock zero;
    zero.Reset(region);
    field.Scatter(zero, region);
    assert(field.IsZero());
    copy.Gather(region, read);
    assert(read.dx[read.Index(69, 4)] == 69);   // a cópia ficou com os valores
}

void TestZeroFieldIsIdentity() {
    std::cout << "[2] campo zero = camada idêntica; restaurar tudo devolve o original\n";
    Doc doc;
    const uint64_t original = doc.Hash();
    const size_t tiles = doc.layer->Grid().ActiveTileCount();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));

    // Restaurar e suavizar sobre campo zero não mexem em nada.
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Restore), kGestureFrom, kGestureTo);
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Smooth), kGestureFrom, kGestureTo);
    assert(doc.Hash() == original && session.GestureCount() == 0);

    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    assert(doc.Hash() != original && session.GestureCount() == 1);
    session.RestoreAll(doc.canvas);
    assert(doc.Hash() == original && session.Field().IsZero());

    // Sem mudança, aplicar não empilha nada e não deixa ladrilho a mais.
    assert(!session.Apply(doc.canvas, doc.history));
    assert(!doc.history.CanUndo() && !session.IsActive());
    assert(doc.layer->Grid().ActiveTileCount() == tiles && doc.Hash() == original);
}

void TestApplyCancelUndo() {
    std::cout << "[3] cancelar devolve o original; aplicar é um passo de desfazer\n";
    Doc doc;
    const uint64_t original = doc.Hash();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    assert(doc.Hash() != original);
    assert(!session.Cancel(doc.canvas).IsEmpty());
    assert(doc.Hash() == original && !session.IsActive() && !doc.history.CanUndo());

    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Bloat), kGestureTo, kGestureTo);
    const uint64_t warped = doc.Hash();
    assert(session.Apply(doc.canvas, doc.history));
    assert(doc.history.UndoSteps() == 1 && doc.history.CurrentMemoryBytes() >= Tile::BYTE_SIZE);
    assert(doc.Hash() == warped);
    assert(doc.history.Undo(doc.canvas) && doc.Hash() == original);
    assert(doc.history.Redo(doc.canvas) && doc.Hash() == warped);
}

void TestModes() {
    std::cout << "[4] cada modo deforma do seu jeito; o mesmo gesto dá os mesmos pixels\n";
    std::vector<uint64_t> seen;
    for (const LiquifyMode mode : {LiquifyMode::Push, LiquifyMode::TwirlCW, LiquifyMode::TwirlCCW,
                                   LiquifyMode::Pinch, LiquifyMode::Bloat, LiquifyMode::Crystals,
                                   LiquifyMode::Edge}) {
        uint64_t hashes[2] = {0, 0};
        for (uint64_t& hash : hashes) {
            Doc doc;
            LiquifySession session;
            assert(session.Begin(doc.canvas, doc.Ids()));
            Gesture(session, doc.canvas, BrushOf(mode), kGestureFrom, kGestureTo);
            hash = doc.Hash();
        }
        assert(hashes[0] == hashes[1]);
        for (const uint64_t other : seen) {
            assert(other != hashes[0]);
        }
        seen.push_back(hashes[0]);
    }
    assert(seen.front() != Doc().Hash());

    // Restaurar por cima de um empurrão devolve o miolo ao original; suavizar muda o campo.
    Doc doc;
    const uint64_t original = doc.Hash();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 100), kGestureFrom, kGestureTo);
    const uint64_t pushed = doc.Hash();
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Smooth, 300), kGestureFrom, kGestureTo);
    assert(doc.Hash() != pushed && doc.Hash() != original);
    LiquifyBrush hard = BrushOf(LiquifyMode::Restore, 700);
    hard.hardness = 1;
    Gesture(session, doc.canvas, hard, kGestureFrom, kGestureTo);
    assert(doc.Hash() == original && session.Field().IsZero());
}

void TestSingleResample() {
    std::cout << "[5] a prévia de vários gestos = uma reamostragem só do original (e o aviso do histórico)\n";
    // Dois documentos iguais com os mesmos gestos: um aplica lendo as camadas, o outro só com o que
    // a sessão guarda (redesenha do original). O passo de desfazer tem de sair igual.
    uint64_t redone[2] = {0, 0};
    for (int detached = 0; detached < 2; ++detached) {
        Doc doc;
        const uint64_t original = doc.Hash();
        LiquifySession session;
        assert(session.Begin(doc.canvas, doc.Ids()));
        Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
        Gesture(session, doc.canvas, BrushOf(LiquifyMode::TwirlCW, 200), kGestureTo, kGestureFrom);
        Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 90, 0.5), kGestureTo, Vec2(120, 330));
        const uint64_t preview = doc.Hash();
        if (detached) {
            assert(session.ApplyDetached(doc.history));
        } else {
            assert(session.Apply(doc.canvas, doc.history));
        }
        assert(doc.history.Undo(doc.canvas) && doc.Hash() == original);
        assert(doc.history.Redo(doc.canvas));
        redone[detached] = doc.Hash();
        assert(redone[detached] == preview);
    }
    assert(redone[0] == redone[1]);
}

void TestGestureUndo() {
    std::cout << "[6] desfazer um gesto dentro da sessão volta ao gesto anterior\n";
    Doc one;
    LiquifySession first;
    assert(first.Begin(one.canvas, one.Ids()));
    Gesture(first, one.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);

    Doc two;
    const uint64_t original = two.Hash();
    LiquifySession second;
    assert(second.Begin(two.canvas, two.Ids()));
    Gesture(second, two.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    Gesture(second, two.canvas, BrushOf(LiquifyMode::Pinch, 260), kGestureTo, Vec2(330, 150));
    assert(two.Hash() != one.Hash());

    RectI dirty;
    assert(second.UndoGesture(two.canvas, dirty) && !dirty.IsEmpty());
    assert(two.Hash() == one.Hash());
    assert(second.UndoGesture(two.canvas, dirty) && two.Hash() == original);
    assert(!second.UndoGesture(two.canvas, dirty));
}

void TestSelectionAndLocks() {
    std::cout << "[7] seleção, transparência bloqueada, camada bloqueada e Linework\n";
    {
        // Fora da seleção nada muda.
        Doc doc;
        Doc untouched;
        const RectI selected(150, 120, 300, 300);
        doc.canvas.GetSelection().SelectRect(selected);
        LiquifySession session;
        assert(session.Begin(doc.canvas, doc.Ids()));
        Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 300), kGestureFrom, kGestureTo);
        bool changed_inside = false;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const bool same = doc.layer->Grid().GetPixel(x, y) == untouched.layer->Grid().GetPixel(x, y);
                assert(same || selected.Contains(x, y));
                changed_inside = changed_inside || !same;
            }
        }
        assert(changed_inside);
    }
    {
        // Transparência bloqueada: o alfa de todo pixel fica o do original.
        Doc doc;
        Doc untouched;
        doc.layer->SetLockTransparency(true);
        LiquifySession session;
        assert(session.Begin(doc.canvas, doc.Ids()));
        Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 300), kGestureFrom, kGestureTo);
        assert(doc.Hash() != untouched.Hash());
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                assert(doc.layer->Grid().GetPixel(x, y).a == untouched.layer->Grid().GetPixel(x, y).a);
            }
        }
    }
    Doc doc;
    doc.layer->SetLocked(true);
    Layer* vector = doc.canvas.AddLayer("Linha", LayerType::VectorLinework).get();
    LiquifySession session;
    assert(!session.Begin(doc.canvas, {doc.layer->Id(), vector->Id()}) && !session.IsActive());
}

void TestNoHalo() {
    std::cout << "[8] interpolação com a cor pesada pelo alfa: borda sem halo escuro\n";
    constexpr int kEdge = 100;
    constexpr int kHalf = 128;   // meio pixel de cobertura
    SparseGrid source;
    for (int y = 0; y < Tile::SIZE; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            source.SetPixel(x, y, Color32(255, 0, 0, 255));   // do outro lado: transparente (cor 0)
        }
    }
    // Campo uniforme de meio pixel para a esquerda da leitura.
    LiquifyField field;
    LiquifyNodeBlock block;
    block.Reset(LiquifyNodesOfPixelTile(0, 0));
    for (float& dx : block.dx) {
        dx = -0.5f;
    }
    field.Scatter(block, block.nodes);

    LiquifyWarpOptions options;
    options.clip = RectI(0, 0, Tile::SIZE, Tile::SIZE);
    SparseGrid dest;
    WarpLiquifyArea(source, field, options.clip, options, dest);
    const Color32 edge = dest.GetPixel(kEdge, kEdge);
    assert(edge.r == 255 && edge.g == 0 && edge.b == 0 && edge.a == kHalf);
    assert(dest.GetPixel(kEdge - 1, kEdge) == Color32(255, 0, 0, 255));
    assert(dest.GetPixel(kEdge + 1, kEdge).a == 0);
}

void TestMaskAndWet() {
    std::cout << "[9] máscara e umidade andam com a tinta e voltam no mesmo desfazer\n";
    Doc doc;
    doc.layer->EnableMask(true);
    for (int y = kBlockY0; y < kBlockY1; ++y) {
        for (int x = kBlockX0; x < kBlockX0 + 60; ++x) {
            doc.layer->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, 255));
            doc.layer->WetGrid().SetPixel(x, y, MakeWetCell(200, 77));
        }
    }
    const uint64_t color = doc.Hash();
    const uint64_t mask = HashGrid(doc.layer->MaskGrid());
    const uint64_t wet = HashGrid(doc.layer->WetGrid());

    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 300), Vec2(150, 200), Vec2(260, 230));
    assert(HashGrid(doc.layer->MaskGrid()) != mask && HashGrid(doc.layer->WetGrid()) != wet);
    // A umidade não mistura células: toda célula molhada continua com o relógio que tinha.
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const Color32 cell = doc.layer->WetGrid().GetPixel(x, y);
            assert(cell.a == 0 || (cell.a == 200 && WetDryAt(cell) == 77));
        }
    }
    assert(session.Apply(doc.canvas, doc.history) && doc.history.UndoSteps() == 1);
    assert(doc.history.Undo(doc.canvas));
    assert(doc.Hash() == color && HashGrid(doc.layer->MaskGrid()) == mask &&
           HashGrid(doc.layer->WetGrid()) == wet);
}

void TestManyLayersOneStep() {
    std::cout << "[10] várias camadas: o mesmo campo, um passo de desfazer\n";
    Doc doc;
    Layer* second = doc.canvas.AddLayer("Cor").get();
    PaintBlock(*second, 91);
    const uint64_t original = doc.Hash();
    const uint64_t second_alone = HashGrid(second->Grid());

    LiquifySession session;
    assert(session.Begin(doc.canvas, {doc.layer->Id(), second->Id()}));
    assert(session.LayerIds().size() == 2);
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    assert(HashGrid(second->Grid()) != second_alone);

    // As duas camadas têm o mesmo alfa (o bloco é igual), então o alfa deformado também é igual.
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            assert(doc.layer->Grid().GetPixel(x, y).a == second->Grid().GetPixel(x, y).a);
        }
    }
    assert(session.Apply(doc.canvas, doc.history));
    assert(doc.history.UndoSteps() == 1);
    assert(doc.history.Undo(doc.canvas) && doc.Hash() == original && !doc.history.CanUndo());
}

void TestBeforeChangeHook() {
    std::cout << "[11] outro passo com a sessão aberta: o liquify entra antes na pilha\n";
    Doc doc;
    const uint64_t original = doc.Hash();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    const uint64_t preview = doc.Hash();

    int fired = 0;
    doc.history.SetBeforeChangeHook([&]() {
        ++fired;
        session.ApplyDetached(doc.history);
    });
    // Outra edição qualquer, feita por cima da prévia.
    doc.history.RecordOpacity(doc.layer->Id(), 1, 0.5f);
    doc.layer->SetOpacity(0.5f);
    assert(fired == 1 && !doc.history.HasBeforeChangeHook() && !session.IsActive());
    assert(doc.history.UndoSteps() == 2);

    assert(doc.history.Undo(doc.canvas) && doc.Hash() == preview && doc.layer->Opacity() == 1);
    assert(doc.history.Undo(doc.canvas) && doc.Hash() == original);
    assert(fired == 1);
}

// Centro de massa do alfa de uma camada.
Vec2 InkCenter(const Layer& layer) {
    double sum_x = 0;
    double sum_y = 0;
    double total = 0;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const double alpha = layer.Grid().GetPixel(x, y).a;
            sum_x += alpha * x;
            sum_y += alpha * y;
            total += alpha;
        }
    }
    assert(total > 0);
    return Vec2(sum_x / total, sum_y / total);
}

void TestDirections() {
    std::cout << "[12] empurrar leva a tinta para onde o ponteiro vai; girar horário desce o que está à direita\n";
    constexpr int kDotRadius = 6;
    constexpr double kTravel = 80;
    constexpr double kMinCarried = 40;   // a tinta acompanha pelo menos metade do caminho
    const Vec2 center(300, 250);
    const auto paint_dot = [&](Layer& layer, Vec2 at) {
        for (int y = -kDotRadius; y <= kDotRadius; ++y) {
            for (int x = -kDotRadius; x <= kDotRadius; ++x) {
                layer.Grid().SetPixel(static_cast<int>(at.x) + x, static_cast<int>(at.y) + y, Color32(0, 0, 0, 255));
            }
        }
    };
    {
        Canvas canvas(kWidth, kHeight, 72);
        Layer* layer = canvas.AddLayer("Ponto").get();
        paint_dot(*layer, center);
        LiquifySession session;
        assert(session.Begin(canvas, {layer->Id()}));
        Gesture(session, canvas, BrushOf(LiquifyMode::Push, 120), center, center + Vec2(kTravel, 0));
        const Vec2 moved = InkCenter(*layer);
        assert(moved.x - center.x > kMinCarried && std::abs(moved.y - center.y) < kDotRadius);
    }
    for (const LiquifyMode mode : {LiquifyMode::TwirlCW, LiquifyMode::TwirlCCW}) {
        Canvas canvas(kWidth, kHeight, 72);
        Layer* layer = canvas.AddLayer("Ponto").get();
        const Vec2 dot = center + Vec2(40, 0);   // à direita do centro do giro
        paint_dot(*layer, dot);
        LiquifySession session;
        assert(session.Begin(canvas, {layer->Id()}));
        session.Press(canvas, BrushOf(mode, 240), center, 1);
        for (int i = 0; i < 8; ++i) {
            session.Dwell(canvas, BrushOf(mode, 240), 1);
        }
        session.Release();
        const double drop = InkCenter(*layer).y - dot.y;
        assert(mode == LiquifyMode::TwirlCW ? drop > kDotRadius : drop < -kDotRadius);
    }
    for (const LiquifyMode mode : {LiquifyMode::Pinch, LiquifyMode::Bloat}) {
        Canvas canvas(kWidth, kHeight, 72);
        Layer* layer = canvas.AddLayer("Ponto").get();
        const Vec2 dot = center + Vec2(40, 0);
        paint_dot(*layer, dot);
        LiquifySession session;
        assert(session.Begin(canvas, {layer->Id()}));
        session.Press(canvas, BrushOf(mode, 240), center, 1);
        for (int i = 0; i < 8; ++i) {
            session.Dwell(canvas, BrushOf(mode, 240), 1);
        }
        session.Release();
        const double away = InkCenter(*layer).x - dot.x;
        assert(mode == LiquifyMode::Bloat ? away > kDotRadius : away < -kDotRadius);
    }
}

// Fixado: o mesmo gesto tem de dar estes pixels em qualquer plataforma (Linux e Windows).
void TestGolden() {
    std::cout << "[13] gesto fixado por hash\n";
    Doc doc;
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 160, 0.8), kGestureFrom, kGestureTo);
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::TwirlCCW, 220, 1), Vec2(300, 220), Vec2(310, 260));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Bloat, 180, 0.7), Vec2(180, 300), Vec2(200, 310));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Smooth, 120, 0.5), Vec2(250, 230), Vec2(280, 250));
    constexpr uint64_t kExpected = 6922494053289960714ULL;
    std::cout << "    hash = " << doc.Hash() << "\n";
    assert(doc.Hash() == kExpected);
}

// O que a réplica do Draw Coop faz ao receber um commit: grava o ladrilho oficial por cima.
void OverwriteTile(Layer& layer, const SparseGrid& official, int tx, int ty) {
    const Tile* tile = official.GetTile(tx, ty);
    if (!tile) {
        layer.Grid().RemoveTile(tx, ty);
        return;
    }
    *layer.Grid().GetOrCreateTile(tx, ty) = *tile;
}

void TestRebase() {
    std::cout << "[14] a sala escreve no meio do gesto: a prévia é refeita por cima do que chegou\n";
    // Tinta de outro participante em dois ladrilhos (um debaixo do pincel, outro longe).
    const auto paint = [](SparseGrid& grid) {
        for (int y = 0; y < 40; ++y) {
            for (int x = 0; x < 40; ++x) {
                grid.SetPixel(210 + x, 190 + y, Color32(250, 250, 20, 255));
                grid.SetPixel(520 + x, 300 + y, Color32(20, 250, 250, 255));
            }
        }
    };
    const std::vector<std::pair<int32_t, int32_t>> tiles = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {2, 1}};
    const LiquifyBrush brush = BrushOf(LiquifyMode::Push);
    const Vec2 middle = (kGestureFrom + kGestureTo) / 2;

    // Referência: a tinta já estava lá antes do gesto.
    Doc reference;
    paint(reference.layer->Grid());
    LiquifySession plain;
    assert(plain.Begin(reference.canvas, reference.Ids()));
    Gesture(plain, reference.canvas, brush, kGestureFrom, kGestureTo);

    Doc doc;
    const SparseGrid official = doc.layer->Grid();
    SparseGrid official_painted = official;
    paint(official_painted);
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    session.Press(doc.canvas, brush, kGestureFrom, 1);
    session.Move(doc.canvas, brush, middle, 1);
    const uint64_t preview = doc.Hash();

    // Ninguém escreveu (a camada ainda mostra a prévia): nada muda.
    assert(session.Rebase(doc.canvas, doc.layer->Id(), tiles).IsEmpty() && doc.Hash() == preview);

    // Confirmação de um gesto anterior: o oficial, igual ao original da sessão, apaga a prévia.
    for (const auto& [tx, ty] : tiles) {
        OverwriteTile(*doc.layer, official, tx, ty);
    }
    assert(doc.Hash() != preview);
    assert(!session.Rebase(doc.canvas, doc.layer->Id(), tiles).IsEmpty() && doc.Hash() == preview);

    // Outro participante pintou: chega o oficial com a tinta dele (sem dizer de que camada).
    for (const auto& [tx, ty] : tiles) {
        OverwriteTile(*doc.layer, official_painted, tx, ty);
    }
    assert(!session.Rebase(doc.canvas, -1, tiles).IsEmpty());
    session.Move(doc.canvas, brush, kGestureTo, 1);
    session.Release();
    assert(doc.Hash() == reference.Hash());

    // O passo de desfazer volta ao oficial com a tinta do outro, e as mudanças saem por camada.
    std::vector<LiquifyLayerChange> changes;
    assert(session.Apply(doc.canvas, doc.history, &changes));
    assert(changes.size() == 1 && changes.front().layer_id == doc.layer->Id() && !changes.front().old_tiles.empty());
    assert(doc.history.Undo(doc.canvas) && HashGrid(doc.layer->Grid()) == HashGrid(official_painted));
}

// Na sala a umidade é do anfitrião: a sessão aberta sem ela não a deforma.
void TestWithoutWet() {
    std::cout << "[15] sessão sem a umidade: a tinta deforma, a umidade fica\n";
    Doc doc;
    for (int y = kBlockY0; y < kBlockY1; ++y) {
        for (int x = kBlockX0; x < kBlockX0 + 60; ++x) {
            doc.layer->WetGrid().SetPixel(x, y, MakeWetCell(200, 77));
        }
    }
    const uint64_t color = doc.Hash();
    const uint64_t wet = HashGrid(doc.layer->WetGrid());
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids(), /*with_wet=*/false));
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Push, 300), Vec2(150, 200), Vec2(260, 230));
    assert(doc.Hash() != color && HashGrid(doc.layer->WetGrid()) == wet);
}

void TestVisibleTargets() {
    std::cout << "[16] alvos \"todas as visíveis\": só raster à mostra e desbloqueada, em qualquer pasta\n";
    Canvas canvas(kWidth, kHeight, 72);
    Layer* loose = canvas.GetLayer(0);   // a camada com que todo canvas nasce
    Layer* group = canvas.AddFolder("Grupo").get();
    Layer* inside = canvas.AddLayer("Dentro").get();
    Layer* hidden = canvas.AddLayer("Oculta").get();
    Layer* hidden_group = canvas.AddFolder("Grupo oculto").get();
    Layer* under_hidden = canvas.AddLayer("Em grupo oculto").get();
    Layer* locked = canvas.AddLayer("Bloqueada").get();
    Layer* locked_group = canvas.AddFolder("Grupo bloqueado").get();
    Layer* under_locked = canvas.AddLayer("Em grupo bloqueado").get();
    Layer* vector = canvas.AddLayer("Linha", LayerType::VectorLinework).get();
    inside->SetParentFolderId(group->Id());
    hidden->SetParentFolderId(group->Id());
    hidden->SetVisible(false);
    under_hidden->SetParentFolderId(hidden_group->Id());
    hidden_group->SetVisible(false);
    locked->SetLocked(true);
    under_locked->SetParentFolderId(locked_group->Id());
    locked_group->SetLocked(true);
    (void)vector;

    // A camada ativa não entra na conta.
    canvas.SetActiveLayerIndex(static_cast<size_t>(canvas.FindLayerIndexById(under_hidden->Id())));
    const std::vector<int> visible = CollectVisibleRasterTargets(canvas);
    assert((visible == std::vector<int>{loose->Id(), inside->Id()}));

    // É o que a sessão recebe: todas com o mesmo campo.
    PaintBlock(*loose, 0);
    PaintBlock(*inside, 50);
    PaintBlock(*hidden, 100);
    const uint64_t hidden_pixels = HashGrid(hidden->Grid());
    LiquifySession session;
    assert(session.Begin(canvas, visible) && session.LayerIds() == visible);
    Gesture(session, canvas, BrushOf(LiquifyMode::Push), kGestureFrom, kGestureTo);
    assert(HashGrid(hidden->Grid()) == hidden_pixels);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            assert(loose->Grid().GetPixel(x, y).a == inside->Grid().GetPixel(x, y).a);
        }
    }
}

// Cristais, Borda e Distorção: o que cada um faz com a tinta, e os pixels fixados por hash.
void TestCrystalsEdgeDistortion() {
    std::cout << "[17] borda aperta contra a linha; cristais espalha em cacos; distorção não toca no parado\n";
    const Vec2 center(300, 250);
    {
        // Tinta 40 px abaixo de um traço horizontal: sobe para a linha e não anda ao longo dela.
        constexpr int kDotRadius = 6;
        Canvas canvas(kWidth, kHeight, 72);
        Layer* layer = canvas.AddLayer("Ponto").get();
        const Vec2 dot = center + Vec2(0, 40);
        for (int y = -kDotRadius; y <= kDotRadius; ++y) {
            for (int x = -kDotRadius; x <= kDotRadius; ++x) {
                layer->Grid().SetPixel(static_cast<int>(dot.x) + x, static_cast<int>(dot.y) + y, Color32(0, 0, 0, 255));
            }
        }
        const uint64_t before = HashGrid(layer->Grid());
        LiquifySession session;
        assert(session.Begin(canvas, {layer->Id()}));
        const LiquifyBrush edge = BrushOf(LiquifyMode::Edge, 240);
        session.Press(canvas, edge, center - Vec2(60, 0), 1);
        session.Dwell(canvas, edge, 1);
        assert(HashGrid(layer->Grid()) == before);   // sem movimento ainda não há linha
        session.Move(canvas, edge, center + Vec2(60, 0), 1);
        session.Move(canvas, edge, center, 1);   // volta pela mesma linha: segue apertando
        for (int i = 0; i < 8; ++i) {
            session.Dwell(canvas, edge, 1);
        }
        session.Release();
        const Vec2 moved = InkCenter(*layer);
        assert(moved.y < dot.y - kDotRadius && moved.y > center.y && std::abs(moved.x - dot.x) < 1);
    }

    // Distorção sozinha não deforma: soltar sem arrastar no Empurrar segue sem mudar nada, e
    // Restaurar não a usa.
    Doc plain;
    Doc bent;
    LiquifyBrush brush = BrushOf(LiquifyMode::Push, 160);
    LiquifySession first;
    LiquifySession second;
    assert(first.Begin(plain.canvas, plain.Ids()) && second.Begin(bent.canvas, bent.Ids()));
    Gesture(first, plain.canvas, brush, kGestureFrom, kGestureTo);
    brush.distortion = 1;
    second.Press(bent.canvas, brush, kGestureFrom, 1);
    second.Release();
    assert(second.GestureCount() == 0 && second.Field().IsZero());
    Gesture(second, bent.canvas, brush, kGestureFrom, kGestureTo);
    assert(bent.Hash() != plain.Hash());
    const uint64_t original = Doc().Hash();
    LiquifyBrush restore = BrushOf(LiquifyMode::Restore, 900);
    restore.hardness = 1;
    restore.distortion = 1;
    Gesture(second, bent.canvas, restore, kGestureFrom, kGestureTo);
    assert(bent.Hash() == original);

    Doc doc;
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    LiquifyBrush crystals = BrushOf(LiquifyMode::Crystals, 220, 0.9);
    Gesture(session, doc.canvas, crystals, center, center + Vec2(20, 10));
    LiquifyBrush edge = BrushOf(LiquifyMode::Edge, 180);
    edge.distortion = 0.6;
    Gesture(session, doc.canvas, edge, Vec2(150, 150), Vec2(260, 180));
    constexpr uint64_t kExpected = 15185411764687044662ULL;
    std::cout << "    hash = " << doc.Hash() << "\n";
    assert(doc.Hash() == kExpected);
}

void TestCoast() {
    std::cout << "[18] inércia: segue, enfraquece, para sozinha e é um gesto só\n";
    LiquifyBrush brush = BrushOf(LiquifyMode::Push, 160);
    const Vec2 velocity(12, 4);
    Doc doc;
    const uint64_t original = doc.Hash();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    const auto drag = [&]() {
        session.Press(doc.canvas, brush, kGestureFrom, 1);
        session.Move(doc.canvas, brush, kGestureTo, 1);
    };
    drag();
    const uint64_t released = doc.Hash();
    assert(!session.StartCoast(brush, velocity, 1));   // inércia em zero
    brush.momentum = 1;
    assert(!session.StartCoast(brush, Vec2(), 1));     // Empurrar parado não tem embalo
    const LiquifyBrush smooth = [&]() { LiquifyBrush b = brush; b.mode = LiquifyMode::Smooth; return b; }();
    assert(!session.StartCoast(smooth, velocity, 1));
    assert(session.StartCoast(brush, velocity, 1) && session.InGesture());
    assert(session.Move(doc.canvas, brush, kGestureFrom, 1).IsEmpty());   // o ponteiro já não manda
    int steps = 0;
    while (session.IsCoasting()) {
        session.CoastStep(doc.canvas);
        ++steps;
    }
    session.Release();
    assert(steps == kLiquifyCoastMaxSteps && !session.InGesture() && session.GestureCount() == 1);
    const uint64_t coasted = doc.Hash();
    assert(coasted != released);
    RectI dirty;
    assert(session.UndoGesture(doc.canvas, dirty) && doc.Hash() == original);

    // O mesmo gesto, os mesmos pixels; soltar no meio interrompe.
    drag();
    assert(session.StartCoast(brush, velocity, 1));
    session.CoastStep(doc.canvas);
    session.Release();
    assert(!session.IsCoasting() && doc.Hash() != coasted);
    assert(session.UndoGesture(doc.canvas, dirty));
    drag();
    assert(session.StartCoast(brush, velocity, 1));
    while (session.IsCoasting()) {
        session.CoastStep(doc.canvas);
    }
    session.Release();
    assert(doc.Hash() == coasted);
}

void TestAdjust() {
    std::cout << "[19] ajustar: vai e volta sem perda, conta como um gesto, o próximo gesto parte dele\n";
    Doc doc;
    const uint64_t original = doc.Hash();
    LiquifySession session;
    assert(session.Begin(doc.canvas, doc.Ids()));
    assert(!session.CanAdjust() && session.Adjust(doc.canvas, 0.5).IsEmpty());   // nada deformado
    const LiquifyBrush push = BrushOf(LiquifyMode::Push);
    Gesture(session, doc.canvas, push, kGestureFrom, kGestureTo);
    Gesture(session, doc.canvas, BrushOf(LiquifyMode::Bloat, 200), kGestureTo, kGestureFrom);
    const uint64_t full = doc.Hash();

    assert(!session.Adjust(doc.canvas, 0.5).IsEmpty() && session.AdjustAmount() == 0.5);
    const uint64_t half = doc.Hash();
    assert(half != full && half != original && session.GestureCount() == 3);
    session.Adjust(doc.canvas, 0);
    assert(doc.Hash() == original && session.CanAdjust());
    session.Adjust(doc.canvas, 1);
    assert(doc.Hash() == full);
    session.Adjust(doc.canvas, 0.5);
    assert(doc.Hash() == half && session.GestureCount() == 3);

    // Outro gesto fecha o ajuste; desfazer volta a ele e depois aos 100%.
    Gesture(session, doc.canvas, push, kGestureTo, Vec2(330, 150));
    assert(session.AdjustAmount() == 1 && doc.Hash() != half);
    RectI dirty;
    assert(session.UndoGesture(doc.canvas, dirty) && doc.Hash() == half);
    assert(session.UndoGesture(doc.canvas, dirty) && doc.Hash() == full);

    // O ajuste vai no passo de desfazer, pelos dois caminhos de aplicar.
    session.Adjust(doc.canvas, 0.5);
    assert(session.ApplyDetached(doc.history));
    assert(doc.history.Undo(doc.canvas) && doc.Hash() == original);
    assert(doc.history.Redo(doc.canvas) && doc.Hash() == half);
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestField();
    TestZeroFieldIsIdentity();
    TestApplyCancelUndo();
    TestModes();
    TestSingleResample();
    TestGestureUndo();
    TestSelectionAndLocks();
    TestNoHalo();
    TestMaskAndWet();
    TestManyLayersOneStep();
    TestBeforeChangeHook();
    TestDirections();
    TestGolden();
    TestRebase();
    TestWithoutWet();
    TestVisibleTargets();
    TestCrystalsEdgeDistortion();
    TestCoast();
    TestAdjust();
    std::cout << "Liquify OK\n";
    return 0;
}
