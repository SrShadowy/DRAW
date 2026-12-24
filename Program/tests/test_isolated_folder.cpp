// Pasta isolada: o conteúdo é composto sozinho e só então misturado, com o modo e a opacidade da
// pasta. Sem a marca a pasta só organiza, e o modo gravado nela continua sem efeito.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/psd_reader.hpp"
#include "../src/io/psd_writer.hpp"
#include "../src/render/layer_sandwich.hpp"
#include "../src/render/renderer.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 64;
constexpr int kRounding = 1;   // compor em dois passos arredonda uma vez a mais
const Color32 kPaperBlue(40, 90, 200, 255);
const Color32 kOrange(230, 140, 30, 180);
const Color32 kGreen(30, 200, 90, 255);

void Fill(Layer& layer, Color32 color, int x0 = 0, int x1 = kSide) {
    for (int y = 0; y < kSide; ++y) {
        for (int x = x0; x < x1; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
    layer.BumpRevision();
}

// Fundo, "a" (e "b" por cima dela, na metade direita) numa pasta, e uma camada vazia no topo.
struct Doc {
    Canvas canvas{kSide, kSide, 300.0};
    Layer* a = nullptr;
    Layer* b = nullptr;
    Layer* folder = nullptr;
    Layer* top = nullptr;

    Doc() {
        Fill(*canvas.GetLayer(0), kPaperBlue);
        a = canvas.AddLayer("a").get();
        b = canvas.AddLayer("b").get();
        folder = canvas.AddFolder("Pasta").get();
        top = canvas.AddLayer("topo").get();
        a->SetParentFolderId(folder->Id());
        b->SetParentFolderId(folder->Id());
        Fill(*a, kOrange);
        Fill(*b, kGreen, kSide / 2);
    }
};

std::vector<Color32> Composite(const Canvas& canvas) {
    std::vector<Color32> out(Tile::PIXEL_COUNT, Color32::Transparent());
    std::vector<TileRef> refs;
    Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, refs, out.data());
    return out;
}

bool Near(Color32 p, Color32 q, int tolerance = kRounding) {
    return std::abs(p.r - q.r) <= tolerance && std::abs(p.g - q.g) <= tolerance &&
           std::abs(p.b - q.b) <= tolerance && std::abs(p.a - q.a) <= tolerance;
}

bool Near(const std::vector<Color32>& p, const std::vector<Color32>& q) {
    for (size_t i = 0; i < p.size(); ++i) {
        if (!Near(p[i], q[i])) {
            return false;
        }
    }
    return true;
}

void TestPlainFolderIsUntouched() {
    std::cout << "[1] pasta comum: igual a antes, mesmo com um modo gravado\n";
    Doc doc;
    const std::vector<Color32> before = Composite(doc.canvas);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    assert(Composite(doc.canvas) == before);
    doc.a->SetParentFolderId(0);
    doc.b->SetParentFolderId(0);
    assert(Composite(doc.canvas) == before);
}

void TestModeAndOpacityBelongToTheFolder() {
    std::cout << "[2] o modo e a opacidade da pasta valem para o conjunto\n";
    // Com uma camada só, a pasta isolada dá a mesma imagem que a camada com aquele modo e opacidade.
    Doc doc;
    Fill(*doc.b, Color32::Transparent());
    doc.a->SetBlendMode(BlendMode::Multiply);
    doc.a->SetOpacity(0.6f);
    const std::vector<Color32> expected = Composite(doc.canvas);
    doc.a->SetBlendMode(BlendMode::Normal);
    doc.a->SetOpacity(1.0f);
    doc.folder->SetIsolated(true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    doc.folder->SetOpacity(0.6f);
    assert(Near(Composite(doc.canvas), expected));

    // Um modo dentro da pasta isolada não alcança o fundo: "a" é a mais de baixo, sai como Normal.
    Doc inner;
    inner.folder->SetIsolated(true);
    const std::vector<Color32> normal = Composite(inner.canvas);
    inner.a->SetBlendMode(BlendMode::Multiply);
    assert(Composite(inner.canvas) == normal);
    inner.folder->SetIsolated(false);
    assert(!Near(Composite(inner.canvas), normal));

    // Opacidade: onde "b" cobre "a", só "b" aparece (a pasta comum deixaria "a" vazar).
    Doc half;
    Fill(*half.a, Color32(230, 140, 30, 255));
    half.folder->SetIsolated(true);
    half.folder->SetOpacity(0.5f);
    const Color32 mixed((kGreen.r + kPaperBlue.r) / 2, (kGreen.g + kPaperBlue.g) / 2, (kGreen.b + kPaperBlue.b) / 2, 255);
    assert(Near(Composite(half.canvas)[kSide - 1], mixed));
}

void TestNestedAndBorder() {
    std::cout << "[3] pasta dentro de pasta, oculta, e com contorno\n";
    Doc doc;
    doc.folder->SetIsolated(true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    doc.folder->SetOpacity(0.5f);
    const std::vector<Color32> alone = Composite(doc.canvas);
    Layer* outer = doc.canvas.AddFolder("fora").get();
    doc.folder->SetParentFolderId(outer->Id());
    assert(Composite(doc.canvas) == alone);   // a de fora é comum
    outer->SetIsolated(true);
    const std::vector<Color32> nested = Composite(doc.canvas);
    assert(!Near(nested, alone));             // o Multiplicar de dentro já não alcança o fundo
    doc.folder->SetBlendMode(BlendMode::Normal);
    assert(Composite(doc.canvas) == nested);
    outer->SetVisible(false);
    assert(Composite(doc.canvas)[0] == kPaperBlue);

    Doc outlined;
    Fill(*outlined.a, Color32::Transparent());
    Fill(*outlined.b, Color32::Transparent());
    Fill(*outlined.a, kGreen, 20, 40);
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(Color32(255, 0, 0, 255));
    border.SetWidthPx(4);
    border.SetHardness(1);
    outlined.folder->SetBorder(border);
    const std::vector<Color32> opaque = Composite(outlined.canvas);
    outlined.folder->SetIsolated(true);
    assert(Composite(outlined.canvas) == opaque);
    outlined.folder->SetOpacity(0.5f);        // miolo e borda juntos
    const std::vector<Color32> faded = Composite(outlined.canvas);
    for (const size_t x : {size_t{30}, size_t{42}}) {
        const Color32 p = opaque[x];
        const Color32 mixed(static_cast<uint8_t>((p.r + kPaperBlue.r) / 2), static_cast<uint8_t>((p.g + kPaperBlue.g) / 2),
                            static_cast<uint8_t>((p.b + kPaperBlue.b) / 2), 255);
        assert(Near(faded[x], mixed));
    }
}

void TestScreenFollowsEdits() {
    std::cout << "[4] a tela (com o cache da base) acompanha o que muda dentro da pasta\n";
    Doc doc;
    doc.folder->SetIsolated(true);
    doc.canvas.SetActiveLayerIndex(doc.canvas.LayerCount() - 1);   // a pasta fica na base guardada
    Renderer renderer(1);
    const auto screen = [&]() {
        std::vector<uint8_t> pixels(kSide * kSide * sizeof(Color32));
        TileSurface target{pixels.data(), kSide * static_cast<int>(sizeof(Color32)), kSide, kSide, false};
        renderer.CompositeRect(doc.canvas, target, RectI(0, 0, kSide, kSide));
        return pixels;
    };
    const auto changes = [&screen](std::vector<uint8_t>& last) {
        std::vector<uint8_t> now = screen();
        const bool changed = now != last;
        last = std::move(now);
        return changed;
    };
    std::vector<uint8_t> last = screen();
    assert(!changes(last));
    doc.a->Grid().SetPixel(3, 3, Color32(255, 255, 255, 255));
    assert(changes(last));
    doc.b->SetOpacity(0.5f);
    assert(changes(last));
    doc.b->SetBlendMode(BlendMode::Multiply);
    assert(changes(last));
    doc.folder->SetBlendMode(BlendMode::Screen);
    assert(changes(last));
    doc.folder->SetIsolated(false);
    assert(changes(last));
}

void TestPicker() {
    std::cout << "[5] o conta-gotas lê a cor que está na tela\n";
    Doc doc;
    doc.folder->SetIsolated(true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    doc.folder->SetOpacity(0.7f);
    doc.a->SetBlendMode(BlendMode::Screen);
    doc.b->SetOpacity(0.5f);
    const std::vector<Color32> shown = Composite(doc.canvas);
    for (const int x : {5, kSide - 5}) {
        assert(Near(doc.canvas.SampleCompositedPixel(x, 0), shown[static_cast<size_t>(x)], 2));
    }
}

void TestUndoAndClone() {
    std::cout << "[6] desfazer e duplicar\n";
    Doc doc;
    HistoryManager history;
    history.RecordBlendMode(doc.folder->Id(), BlendMode::Normal, BlendMode::Multiply, false, true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    doc.folder->SetIsolated(true);
    assert(doc.folder->Clone()->IsolatesContent());
    assert(history.Undo(doc.canvas) && !doc.folder->IsolatesContent() && doc.folder->Mode() == BlendMode::Normal);
    assert(history.Redo(doc.canvas) && doc.folder->IsolatesContent() && doc.folder->Mode() == BlendMode::Multiply);
}

void TestFiles() {
    std::cout << "[7] .draw e .psd: vai e volta; sem pasta isolada o .draw é o de antes\n";
    Doc doc;
    std::vector<uint8_t> plain;
    assert(DrawIO::SaveToBuffer(doc.canvas, plain) == Status::Success);
    doc.folder->SetIsolated(true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    std::vector<uint8_t> bytes;
    assert(DrawIO::SaveToBuffer(doc.canvas, bytes) == Status::Success);
    assert(bytes.size() > plain.size());
    Canvas back;
    assert(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), back) == Status::Success);
    assert(back.FindLayerById(doc.folder->Id())->IsolatesContent());
    assert(Composite(back) == Composite(doc.canvas));
    doc.folder->SetIsolated(false);
    doc.folder->SetBlendMode(BlendMode::Normal);
    std::vector<uint8_t> again;
    assert(DrawIO::SaveToBuffer(doc.canvas, again) == Status::Success && again == plain);

    const std::string path = (std::filesystem::temp_directory_path() / "draw_test_isolated.psd").string();
    for (const bool isolated : {true, false}) {
        doc.folder->SetIsolated(isolated);
        doc.folder->SetBlendMode(isolated ? BlendMode::Multiply : BlendMode::Normal);
        assert(PsdWriter::SaveToFile(path, doc.canvas) == Status::Success);
        Canvas psd;
        assert(PsdReader::LoadFromFile(path, psd) == Status::Success);
        const Layer* folder = psd.GetLayer(3);
        assert(folder->Type() == LayerType::Folder && folder->IsolatesContent() == isolated);
        assert(folder->Mode() == doc.folder->Mode());
        assert(Composite(psd) == Composite(doc.canvas));
    }
    std::filesystem::remove(path);
}

void TestSandwich() {
    std::cout << "[8] camada na placa: não vale dentro da pasta; por cima, a pasta entra com o modo dela\n";
    Doc doc;
    doc.folder->SetIsolated(true);
    doc.folder->SetBlendMode(BlendMode::Multiply);
    assert(!ResolveLayerSandwich(doc.canvas, *doc.a).valid);
    const LayerSandwich below_folder = ResolveLayerSandwich(doc.canvas, *doc.canvas.GetLayer(0));
    assert(below_folder.valid && !below_folder.simple);
    assert(below_folder.above.front().mode == BlendMode::Multiply && below_folder.above.front().layers.size() == 3);
    assert(ResolveLayerSandwich(doc.canvas, *doc.top).valid);
    doc.folder->SetIsolated(false);
    assert(ResolveLayerSandwich(doc.canvas, *doc.a).valid);
}

} // namespace

int main(int, char**) {
    TestPlainFolderIsUntouched();
    TestModeAndOpacityBelongToTheFolder();
    TestNestedAndBorder();
    TestScreenFollowsEdits();
    TestPicker();
    TestUndoAndClone();
    TestFiles();
    TestSandwich();
    std::cout << "IsolatedFolder: todos os testes passaram.\n";
    return 0;
}
