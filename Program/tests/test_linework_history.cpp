#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int32_t kCanvasW = 800;
constexpr int32_t kCanvasH = 600;

ControlNode Node(double x, double y, float weight = 4) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = weight;
    return n;
}

LineworkStroke Stroke(std::vector<ControlNode> nodes) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    return s;
}

bool SameGrid(const SparseGrid& a, const SparseGrid& b) {
    if (a.ActiveTileCount() != b.ActiveTileCount()) {
        return false;
    }
    for (const auto& [key, tile] : a.Tiles()) {
        const Tile* other = b.GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        if (!other || std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) != 0) {
            return false;
        }
    }
    return true;
}

// Pixels da camada == rasterização do zero do modelo atual (pixels e modelo nunca divergem).
bool PixelsMatchModel(const Layer& layer) {
    SparseGrid fresh;
    RasterizeAllLinework(*layer.Linework(), fresh);
    return SameGrid(layer.Grid(), fresh);
}

std::vector<LineworkStrokeId> Order(const Layer& layer) {
    std::vector<LineworkStrokeId> ids;
    for (const auto& s : layer.Linework()->Strokes()) {
        ids.push_back(s.id);
    }
    return ids;
}

struct Fixture {
    Canvas canvas{kCanvasW, kCanvasH};
    HistoryManager history;
    Layer* layer = nullptr;
    int id = 0;

    Fixture() {
        LayerPtr l = canvas.AddLayer("Linhas", LayerType::VectorLinework);
        layer = l.get();
        id = l->Id();
    }
};

} // namespace

static void TestAddUndoRedoKeepsId() {
    std::cout << "[Test 1] Adicionar → desfazer → refazer mantém id e pixels..." << std::endl;
    Fixture f;
    LineworkStrokeId sid = kInvalidStrokeId;
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        sid = tx.AddLineworkStroke(f.id, Stroke({Node(50, 50), Node(300, 120)}));
        tx.Commit();
    }
    assert(sid != kInvalidStrokeId);
    assert(f.layer->Grid().ActiveTileCount() > 0);
    SparseGrid drawn = f.layer->Grid();

    assert(f.history.Undo(f.canvas));
    assert(f.layer->Linework()->Empty());
    assert(f.layer->Grid().ActiveTileCount() == 0);

    assert(f.history.Redo(f.canvas));
    assert(f.layer->Linework()->FindStroke(sid) != nullptr);
    assert(SameGrid(f.layer->Grid(), drawn));

    // Ids novos continuam maiores que o restaurado
    DocumentTransaction tx(f.canvas, f.history, "Pen");
    assert(tx.AddLineworkStroke(f.id, Stroke({Node(10, 10), Node(20, 20)})) > sid);
    tx.Commit();
}

static void TestRemoveUndoRestoresOrder() {
    std::cout << "[Test 2] Remover do meio → desfazer volta na mesma posição..." << std::endl;
    Fixture f;
    std::vector<LineworkStrokeId> ids;
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        ids.push_back(tx.AddLineworkStroke(f.id, Stroke({Node(50, 100), Node(400, 100)})));
        ids.push_back(tx.AddLineworkStroke(f.id, Stroke({Node(200, 20), Node(220, 300)})));
        ids.push_back(tx.AddLineworkStroke(f.id, Stroke({Node(50, 200), Node(400, 200)})));
        tx.Commit();
    }
    const auto original_order = Order(*f.layer);
    SparseGrid original = f.layer->Grid();
    {
        DocumentTransaction tx(f.canvas, f.history, "Apagar traço");
        assert(!tx.RemoveLineworkStroke(f.id, ids[1]).IsEmpty());
        tx.Commit();
    }
    assert(f.layer->Linework()->Strokes().size() == 2);
    assert(PixelsMatchModel(*f.layer));

    assert(f.history.Undo(f.canvas));
    assert(Order(*f.layer) == original_order);
    assert(SameGrid(f.layer->Grid(), original));
}

static void TestDragIsOneStep() {
    std::cout << "[Test 3] Arrastar nó (vários Replace) = um passo de histórico..." << std::endl;
    Fixture f;
    LineworkStrokeId sid = kInvalidStrokeId;
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        sid = tx.AddLineworkStroke(f.id, Stroke({Node(100, 100), Node(200, 150), Node(300, 100)}));
        tx.Commit();
    }
    const size_t steps_before = f.history.UndoSteps();
    {
        DocumentTransaction tx(f.canvas, f.history, "Editar nó");
        for (int i = 1; i <= 20; ++i) {
            LineworkStroke s = *f.layer->Linework()->FindStroke(sid);
            s.nodes[1].position.y = 150 + i * 5;
            assert(!tx.ReplaceLineworkStroke(f.id, sid, s).IsEmpty());
        }
        tx.Commit();
    }
    assert(f.history.UndoSteps() == steps_before + 1);
    assert(f.layer->Linework()->FindStroke(sid)->nodes[1].position.y == 250);

    assert(f.history.Undo(f.canvas));
    assert(f.layer->Linework()->FindStroke(sid)->nodes[1].position.y == 150);
    assert(PixelsMatchModel(*f.layer));
    assert(f.history.Redo(f.canvas));
    assert(f.layer->Linework()->FindStroke(sid)->nodes[1].position.y == 250);
    assert(PixelsMatchModel(*f.layer));
}

static void TestRollbackRestores() {
    std::cout << "[Test 4] Transação sem commit desfaz tudo (rollback)..." << std::endl;
    Fixture f;
    LineworkStrokeId keep = kInvalidStrokeId;
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        keep = tx.AddLineworkStroke(f.id, Stroke({Node(50, 50), Node(250, 50)}));
        tx.Commit();
    }
    SparseGrid before = f.layer->Grid();
    const size_t steps = f.history.UndoSteps();
    {
        DocumentTransaction tx(f.canvas, f.history, "Abortada");
        tx.AddLineworkStroke(f.id, Stroke({Node(10, 300), Node(500, 300)}));
        LineworkStroke moved = *f.layer->Linework()->FindStroke(keep);
        moved.nodes[0].position.y = 400;
        tx.ReplaceLineworkStroke(f.id, keep, moved);
        // sai do escopo sem Commit
    }
    assert(f.history.UndoSteps() == steps);
    assert(f.layer->Linework()->Strokes().size() == 1);
    assert(f.layer->Linework()->FindStroke(keep)->nodes[0].position.y == 50);
    assert(SameGrid(f.layer->Grid(), before));
}

static void TestNestedMergesIntoParent() {
    std::cout << "[Test 5] Transação aninhada: commit da filha entra no pai; rollback da filha não..." << std::endl;
    Fixture f;
    {
        DocumentTransaction parent(f.canvas, f.history, "Pai");
        parent.AddLineworkStroke(f.id, Stroke({Node(50, 50), Node(250, 50)}));
        {
            DocumentTransaction child(f.canvas, f.history, "Filha ok", &parent);
            child.AddLineworkStroke(f.id, Stroke({Node(50, 150), Node(250, 150)}));
            child.Commit();
        }
        {
            DocumentTransaction child(f.canvas, f.history, "Filha abortada", &parent);
            child.AddLineworkStroke(f.id, Stroke({Node(50, 250), Node(250, 250)}));
        }
        assert(f.layer->Linework()->Strokes().size() == 2);
        parent.Commit();
    }
    assert(f.history.UndoSteps() == 1);
    assert(f.history.Undo(f.canvas));
    assert(f.layer->Linework()->Empty());
    assert(f.layer->Grid().ActiveTileCount() == 0);
    assert(f.history.Redo(f.canvas));
    assert(f.layer->Linework()->Strokes().size() == 2);
    assert(PixelsMatchModel(*f.layer));
}

static void TestInterleavedOpsRestoreExactOrder() {
    std::cout << "[Test 6] Mudanças intercaladas em traços diferentes restauram a ordem exata..." << std::endl;
    Fixture f;
    std::vector<LineworkStrokeId> ids;
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        for (int i = 0; i < 5; ++i) {
            ids.push_back(tx.AddLineworkStroke(f.id, Stroke({Node(40, 40 + i * 60), Node(600, 60 + i * 60)})));
        }
        tx.Commit();
    }
    const auto original = Order(*f.layer);
    SparseGrid original_pixels = f.layer->Grid();
    {
        // Editar X, remover Y, remover X: a fusão ingênua de X erraria a posição de Y no undo
        DocumentTransaction tx(f.canvas, f.history, "Misto");
        LineworkStroke x = *f.layer->Linework()->FindStroke(ids[0]);
        x.nodes[1].position.x = 300;
        tx.ReplaceLineworkStroke(f.id, ids[0], x);
        tx.RemoveLineworkStroke(f.id, ids[3]);
        tx.RemoveLineworkStroke(f.id, ids[0]);
        tx.Commit();
    }
    assert(f.history.Undo(f.canvas));
    assert(Order(*f.layer) == original);
    assert(SameGrid(f.layer->Grid(), original_pixels));
    assert(f.history.Redo(f.canvas));
    assert(f.layer->Linework()->Strokes().size() == 3);
    assert(PixelsMatchModel(*f.layer));
}

static void TestSurvivesLayerReorder() {
    std::cout << "[Test 7] Undo acha a camada pelo Id mesmo após reordenar (I1)..." << std::endl;
    Fixture f;
    f.canvas.AddLayer("Outra", LayerType::Raster);
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        tx.AddLineworkStroke(f.id, Stroke({Node(50, 50), Node(250, 50)}));
        tx.Commit();
    }
    const int idx = f.canvas.FindLayerIndexById(f.id);
    f.canvas.MoveLayer(static_cast<size_t>(idx), f.canvas.LayerCount() - 1);
    assert(f.history.Undo(f.canvas));
    assert(f.canvas.FindLayerById(f.id)->Linework()->Empty());
}

static void TestMemoryAccountingAndGuards() {
    std::cout << "[Test 8] Memória do histórico contabilizada; camadas erradas recusadas..." << std::endl;
    Fixture f;
    const size_t before = f.history.CurrentMemoryBytes();
    {
        DocumentTransaction tx(f.canvas, f.history, "Pen");
        std::vector<ControlNode> nodes;
        for (int i = 0; i < 200; ++i) {
            nodes.push_back(Node(10 + i * 3, 100 + (i % 7) * 4));
        }
        tx.AddLineworkStroke(f.id, Stroke(nodes));
        tx.Commit();
    }
    assert(f.history.CurrentMemoryBytes() >= before + 200 * sizeof(ControlNode));

    LayerPtr raster = f.canvas.AddLayer("Raster", LayerType::Raster);
    DocumentTransaction tx(f.canvas, f.history, "Inválida");
    assert(tx.AddLineworkStroke(raster->Id(), Stroke({Node(0, 0), Node(5, 5)})) == kInvalidStrokeId);
    assert(tx.AddLineworkStroke(9999, Stroke({Node(0, 0), Node(5, 5)})) == kInvalidStrokeId);
    assert(tx.RemoveLineworkStroke(f.id, 9999).IsEmpty());
    tx.Commit();
}

int main(int, char**) {
    TestAddUndoRedoKeepsId();
    TestRemoveUndoRestoresOrder();
    TestDragIsOneStep();
    TestRollbackRestores();
    TestNestedMergesIntoParent();
    TestInterleavedOpsRestoreExactOrder();
    TestSurvivesLayerReorder();
    TestMemoryAccountingAndGuards();
    std::cout << "LineworkHistory: todos os testes passaram." << std::endl;
    return 0;
}
