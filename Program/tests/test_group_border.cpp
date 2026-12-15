// Contorno de grupo: efeito vivo sobre a silhueta combinada da pasta, sem mudar pixels,
// com desfazer, ida e volta no .draw e no estado da árvore do coop.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/render/renderer.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kWhite(255, 255, 255, 255);
const Color32 kRed(220, 20, 20, 255);

Canvas MakeCanvas() {
    Canvas canvas(64, 64, 300.0);
    canvas.ClearLayers();
    LayerPtr folder = canvas.AddFolder("Grupo");
    LayerPtr child = canvas.AddLayer("Linha", LayerType::Raster);
    child->SetParentFolderId(folder->Id());
    // Um quadrado de 20x20 em volta do centro: a silhueta do grupo é só ele.
    for (int y = 22; y < 42; ++y) {
        for (int x = 22; x < 42; ++x) {
            child->Grid().SetPixel(x, y, kWhite);
        }
    }
    return canvas;
}

std::vector<Color32> Composite(const Canvas& canvas) {
    std::vector<Color32> out(Tile::PIXEL_COUNT, Color32::Transparent());
    std::vector<TileRef> refs;
    Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, refs, out.data());
    return out;
}

void TestEffect() {
    std::cout << "[Teste 1] Borda envolve o grupo, sem tocar nos pixels\n";
    Canvas canvas = MakeCanvas();
    const std::vector<Color32> plain = Composite(canvas);
    assert(plain[32 * Tile::SIZE + 32] == kWhite);
    assert(plain[32 * Tile::SIZE + 48].a == 0);

    Layer* folder = canvas.FindLayerById(canvas.GetLayer(0)->Id());
    assert(folder && folder->Type() == LayerType::Folder);
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(kRed);
    border.SetWidthPx(4);
    border.SetHardness(1);
    folder->SetBorder(border);

    const std::vector<Color32> outlined = Composite(canvas);
    assert(outlined[32 * Tile::SIZE + 32] == kWhite);                 // interior intacto
    const Color32 edge = outlined[32 * Tile::SIZE + 44];
    assert(edge.a > 0 && edge.r > edge.g && edge.r > edge.b);          // borda vermelha
    assert(outlined[32 * Tile::SIZE + 50].a == 0);                     // fora da largura
    assert(canvas.GetLayer(1)->Grid().GetPixel(32, 45).a == 0);        // pixels não mudaram
}

void TestSoft() {
    std::cout << "[Teste 2] Borda suave termina antes da dura\n";
    Canvas canvas = MakeCanvas();
    Layer* folder = canvas.GetLayer(0);
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(kRed);
    border.SetWidthPx(8);
    border.SetHardness(1);
    folder->SetBorder(border);
    const std::vector<Color32> hard = Composite(canvas);
    border.SetHardness(0);
    folder->SetBorder(border);
    const std::vector<Color32> soft = Composite(canvas);
    assert(hard[32 * Tile::SIZE + 48].a > soft[32 * Tile::SIZE + 48].a);
}

void TestUndo() {
    std::cout << "[Teste 3] Um passo de desfazer devolve o efeito\n";
    Canvas canvas = MakeCanvas();
    Layer* folder = canvas.GetLayer(0);
    HistoryManager history;
    const BorderEffect old = folder->Border();
    BorderEffect next;
    next.SetEnabled(true);
    next.SetColor(kRed);
    history.RecordBorder(folder->Id(), old, next);
    folder->SetBorder(next);
    assert(folder->HasBorder());
    assert(history.Undo(canvas) && !folder->HasBorder());
    assert(history.Redo(canvas) && folder->Border() == next);
}

void TestFile() {
    std::cout << "[Teste 4] .draw: efeito vai e volta; sem efeito o arquivo é o de antes\n";
    Canvas canvas = MakeCanvas();
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(kRed);
    border.SetWidthPx(6);
    border.SetHardness(0.25);
    border.SetOpacity(0.75);
    canvas.GetLayer(0)->SetBorder(border);

    std::vector<uint8_t> bytes;
    assert(DrawIO::SaveToBuffer(canvas, bytes) == Status::Success);
    Canvas back;
    assert(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), back) == Status::Success);
    assert(back.GetLayer(0)->Border() == border);
    assert(Composite(back)[32 * Tile::SIZE + 45].a > 0);

    Canvas plain = MakeCanvas();
    std::vector<uint8_t> plain_bytes;
    assert(DrawIO::SaveToBuffer(plain, plain_bytes) == Status::Success);
    Canvas plain_back;
    assert(DrawIO::LoadFromBuffer(plain_bytes.data(), plain_bytes.size(), plain_back) == Status::Success);
    assert(!plain_back.GetLayer(0)->HasBorder());
}

BorderEffect RedBorder(double width_px) {
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(kRed);
    border.SetWidthPx(width_px);
    border.SetHardness(1);
    return border;
}

void TestPlainLayer() {
    std::cout << "[Teste 5] Camada comum: contorno no que ela desenha, com modo e opacidade por cima\n";
    Canvas canvas = MakeCanvas();
    Layer* folder = canvas.GetLayer(0);
    Layer* child = canvas.GetLayer(1);
    child->SetBorder(RedBorder(4));
    const std::vector<Color32> grouped = Composite(canvas);
    assert(grouped[32 * Tile::SIZE + 32] == kWhite);
    const Color32 edge = grouped[32 * Tile::SIZE + 44];
    assert(edge.a > 0 && edge.r > edge.g && edge.r > edge.b);
    assert(grouped[32 * Tile::SIZE + 50].a == 0);
    assert(child->Grid().GetPixel(32, 45).a == 0);

    // Igual à mesma camada contornada fora de pasta: a pasta sem efeito não muda nada.
    child->SetParentFolderId(0);
    canvas.RemoveLayer(static_cast<size_t>(canvas.FindLayerIndexById(folder->Id())));
    assert(canvas.LayerCount() == 1);
    assert(Composite(canvas) == grouped);

    // Opacidade da camada vale para o miolo e a borda juntos (a borda não aparece pelo miolo).
    canvas.GetLayer(0)->SetOpacity(0.5f);
    const std::vector<Color32> half = Composite(canvas);
    assert(half[32 * Tile::SIZE + 32].a < 200 && half[32 * Tile::SIZE + 32].a > 100);
    assert(half[32 * Tile::SIZE + 32].r > 200);                          // miolo segue branco
    assert(half[32 * Tile::SIZE + 44].a < edge.a);
}

void TestLayerInsideOutlinedFolder() {
    std::cout << "[Teste 6] Camada contornada dentro de pasta contornada: a pasta contorna o conjunto\n";
    Canvas canvas = MakeCanvas();
    canvas.GetLayer(1)->SetBorder(RedBorder(4));
    BorderEffect outer = RedBorder(4);
    outer.SetColor(Color32(20, 20, 220, 255));
    canvas.GetLayer(0)->SetBorder(outer);
    const std::vector<Color32> both = Composite(canvas);
    const Color32 inner_edge = both[32 * Tile::SIZE + 43];
    const Color32 outer_edge = both[32 * Tile::SIZE + 47];
    assert(inner_edge.r > inner_edge.b);                                // vermelho da camada
    assert(outer_edge.a > 0 && outer_edge.b > outer_edge.r);            // azul da pasta, por fora
}

} // namespace

int main(int, char**) {
    TestEffect();
    TestSoft();
    TestUndo();
    TestFile();
    TestPlainLayer();
    TestLayerInsideOutlinedFolder();
    std::cout << "GroupBorder: todos os testes passaram.\n";
    return 0;
}
