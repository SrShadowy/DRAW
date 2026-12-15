#include "../src/core/canvas/canvas.hpp"
#include "../src/core/canvas/canvas_snapshot.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/io/draw_io.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

using namespace Draw;

namespace {

const std::string kPathA = "/tmp/opencode/snapshot_a.draw";
const std::string kPathB = "/tmp/opencode/snapshot_b.draw";

std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

ControlNode Node(double x, double y) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = 5;
    return n;
}

Canvas BuildCanvas() {
    Canvas canvas(512, 384, 300.0);
    canvas.SetPaperColor(Color32(10, 20, 30, 255));
    canvas.SetModified(true);

    Layer* base = canvas.ActiveLayer();
    assert(base);
    base->SetName("Fundo");
    base->SetOpacity(0.75f);
    base->EnableMask(true);
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 80; ++x) {
            base->Grid().SetPixel(x, y, Color32(x & 0xFF, y & 0xFF, 40, 255));
            base->MaskGrid().SetPixel(x, y, Color32(255, 255, 255, 128));
        }
    }

    canvas.GetSelection().SelectRect(RectI(5, 5, 100, 100));

    Layer* linework = canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
    LineworkStroke stroke;
    stroke.nodes = {Node(30, 30), Node(150, 90), Node(300, 50)};
    stroke.interpolation = LineworkInterpolation::Linear;
    linework->Linework()->AddStroke(stroke);
    RasterizeAllLinework(*linework->Linework(), linework->Grid());

    canvas.SetActiveLayerIndex(1);
    return canvas;
}

} // namespace

// As duas formas de snapshot cumprem o mesmo contrato para quem lê: cópia profunda (DeepCopyCanvas)
// e ladrilhos divididos com cópia na escrita (ShareCanvasSnapshot).
using SnapshotFn = CanvasPtr (*)(const Canvas&);

static void TestSnapshotIsFaithful(SnapshotFn make_snapshot, const char* label) {
    std::cout << "[Test 1] " << label << ": arquivo identico ao do original..." << std::endl;
    Canvas src = BuildCanvas();
    CanvasPtr copy = make_snapshot(src);
    assert(copy);

    std::remove(kPathA.c_str());
    std::remove(kPathB.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    assert(IsOk(DrawIO::Save(kPathB, *copy)));
    const auto bytes_src = ReadFile(kPathA);
    assert(!bytes_src.empty());
    assert(bytes_src == ReadFile(kPathB));

    assert(copy->Width() == src.Width() && copy->Height() == src.Height());
    assert(copy->DPI() == src.DPI() && copy->PaperColor() == src.PaperColor());
    assert(copy->IsModified() == src.IsModified());
    assert(copy->LayerCount() == src.LayerCount());
    assert(copy->ActiveLayerIndex() == src.ActiveLayerIndex());
    assert(copy->GetLayer(0)->Name() == "Fundo");
    assert(copy->GetLayer(0)->Opacity() == 0.75f);
    assert(copy->GetLayer(0)->HasMask());
    assert(copy->GetSelection().HasSelection());
    assert(copy->GetLayer(1)->Linework() != nullptr);
    assert(copy->GetLayer(1)->Linework()->Strokes().size() == 1);
}

static void TestSnapshotIsIndependent(SnapshotFn make_snapshot, const char* label) {
    std::cout << "[Test 2] " << label << ": mutar o original NAO altera o snapshot..." << std::endl;
    Canvas src = BuildCanvas();
    CanvasPtr copy = make_snapshot(src);

    const Color32 before_pixel = copy->GetLayer(0)->Grid().GetPixel(30, 30);
    const double before_node_x = copy->GetLayer(1)->Linework()->Strokes()[0].nodes[1].position.x;

    // Pixel, mascara, selecao, no vetorial e papel: tudo muda no original
    src.GetLayer(0)->Grid().SetPixel(30, 30, Color32(250, 1, 2, 255));
    src.GetLayer(0)->MaskGrid().SetPixel(30, 30, Color32(0, 0, 0, 0));
    src.GetSelection().Clear();
    src.SetPaperColor(Color32(200, 200, 200, 255));
    LineworkStroke moved = src.GetLayer(1)->Linework()->Strokes()[0];
    moved.nodes[1].position.x = 999;
    src.GetLayer(1)->Linework()->ReplaceStroke(moved.id, std::move(moved));

    assert(copy->GetLayer(0)->Grid().GetPixel(30, 30) == before_pixel);
    assert(copy->GetLayer(0)->MaskGrid().GetPixel(30, 30).a == 128);
    assert(copy->GetSelection().HasSelection());
    assert(copy->PaperColor() == Color32(10, 20, 30, 255));
    assert(copy->GetLayer(1)->Linework()->Strokes()[0].nodes[1].position.x == before_node_x);

    // A copia continua serializando exatamente como antes da mutacao
    std::remove(kPathB.c_str());
    assert(IsOk(DrawIO::Save(kPathB, *copy)));
    Canvas reloaded(1, 1);
    assert(IsOk(DrawIO::Load(kPathB, reloaded)));
    assert(reloaded.GetLayer(0)->Grid().GetPixel(30, 30) == before_pixel);
    assert(reloaded.GetLayer(1)->Linework() != nullptr);
}

// Snapshot compartilhado: nasce sem copiar pixel e só o ladrilho que alguém escreve é copiado.
static void TestSharedSnapshotCopiesOnWrite() {
    std::cout << "[Test 3] Snapshot compartilhado copia so o ladrilho escrito..." << std::endl;
    Canvas src = BuildCanvas();
    const Canvas& live = src;
    CanvasPtr snapshot = ShareCanvasSnapshot(src);
    const Canvas& frozen = *snapshot;
    // Acesso const: olha o ladrilho sem pedir para escrever (não destaca).
    const auto tile_of = [](const Canvas& canvas, size_t layer, int32_t tx, int32_t ty) {
        return canvas.GetLayer(layer)->Grid().GetTile(tx, ty);
    };

    // Nasce dividindo: o mesmo ladrilho nas duas grades, em todas as camadas e na máscara.
    assert(tile_of(live, 0, 0, 0) != nullptr && tile_of(live, 0, 0, 0) == tile_of(frozen, 0, 0, 0));
    assert(tile_of(live, 1, 0, 0) != nullptr && tile_of(live, 1, 0, 0) == tile_of(frozen, 1, 0, 0));
    assert(tile_of(live, 1, 1, 0) != nullptr && tile_of(live, 1, 1, 0) == tile_of(frozen, 1, 1, 0));
    assert(live.GetLayer(0)->MaskGrid().GetTile(0, 0) == frozen.GetLayer(0)->MaskGrid().GetTile(0, 0));
    const uint32_t revision_before = tile_of(frozen, 0, 0, 0)->Revision();
    const Color32 neighbor_before = frozen.GetLayer(0)->Grid().GetPixel(40, 40);

    // Escrever no original destaca só aquele ladrilho, com o resto do conteúdo junto.
    const Color32 fresh(250, 1, 2, 255);
    src.GetLayer(0)->Grid().SetPixel(30, 30, fresh);
    assert(tile_of(live, 0, 0, 0) != tile_of(frozen, 0, 0, 0));
    assert(live.GetLayer(0)->Grid().GetPixel(30, 30) == fresh);
    assert(frozen.GetLayer(0)->Grid().GetPixel(30, 30) != fresh);
    assert(live.GetLayer(0)->Grid().GetPixel(40, 40) == neighbor_before);
    assert(tile_of(frozen, 0, 0, 0)->Revision() == revision_before);
    assert(tile_of(live, 1, 0, 0) == tile_of(frozen, 1, 0, 0));   // os outros seguem divididos

    // Segunda escrita no mesmo ladrilho não copia de novo.
    const Tile* detached = tile_of(live, 0, 0, 0);
    src.GetLayer(0)->Grid().SetPixel(31, 30, fresh);
    assert(tile_of(live, 0, 0, 0) == detached);

    // Escrever pelo snapshot também destaca: nenhuma das duas grades enxerga a escrita da outra.
    const Color32 live_pixel = live.GetLayer(1)->Grid().GetPixel(5, 5);
    snapshot->GetLayer(1)->Grid().SetPixel(5, 5, fresh);
    assert(live.GetLayer(1)->Grid().GetPixel(5, 5) == live_pixel);
    assert(tile_of(live, 1, 0, 0) != tile_of(frozen, 1, 0, 0));

    // Snapshot liberado: o original volta a ser dono único e pedir o ladrilho para escrita não copia.
    const Tile* still_shared = tile_of(live, 1, 1, 0);
    assert(still_shared == tile_of(frozen, 1, 1, 0));
    snapshot.reset();
    assert(src.GetLayer(1)->Grid().GetTile(1, 0) == still_shared);
}

int main(int, char**) {
    TestSnapshotIsFaithful(&DeepCopyCanvas, "Copia profunda");
    TestSnapshotIsIndependent(&DeepCopyCanvas, "Copia profunda");
    TestSnapshotIsFaithful(&ShareCanvasSnapshot, "Snapshot compartilhado");
    TestSnapshotIsIndependent(&ShareCanvasSnapshot, "Snapshot compartilhado");
    TestSharedSnapshotCopiesOnWrite();
    std::remove(kPathA.c_str());
    std::remove(kPathB.c_str());
    std::cout << "CanvasSnapshot: todos os testes passaram." << std::endl;
    return 0;
}
