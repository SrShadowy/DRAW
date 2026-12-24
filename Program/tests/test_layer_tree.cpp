// F38 — visibilidade e opacidade em grupos aninhados: ocultar o grupo de cima esconde tudo o que
// está dentro, em qualquer profundidade, no compositor e no conta-gotas. F39a — quais camadas um
// gesto de mover/transformar alcança (seleção do painel + conteúdo de grupo).
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer_tree.hpp"
#include "../src/io/image_exporter.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSize = 64;
constexpr int kBlockStart = 16;
constexpr int kBlockEnd = 48;
constexpr int kProbe = 32;   // dentro do bloco pintado
const Color32 kInk(200, 40, 40, 255);

void PaintBlock(Layer& layer, Color32 color) {
    for (int y = kBlockStart; y < kBlockEnd; ++y) {
        for (int x = kBlockStart; x < kBlockEnd; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

std::vector<uint8_t> Composite(const Canvas& canvas) {
    return ImageExporter::RenderToRgba(canvas, /*flatten_paper=*/true).rgba8888;
}

// Canvas com a árvore A → B → C: pasta A, pasta B dentro de A, camada C dentro de B.
struct Tree {
    Canvas canvas{kSize, kSize, 72};
    Layer* a = nullptr;
    Layer* b = nullptr;
    Layer* c = nullptr;

    Tree() {
        a = canvas.AddFolder("A").get();
        b = canvas.AddFolder("B").get();
        c = canvas.AddLayer("C").get();
        b->SetParentFolderId(a->Id());
        c->SetParentFolderId(b->Id());
        PaintBlock(*c, kInk);
    }
};

void TestHidingTopGroupHidesDescendants() {
    std::cout << "[1] ocultar o grupo de cima esconde netos; mostrar devolve os mesmos pixels\n";
    Tree t;
    const Canvas empty(kSize, kSize, 72);
    const auto shown = Composite(t.canvas);
    assert(shown != Composite(empty));

    t.a->SetVisible(false);
    assert(!IsLayerEffectivelyVisible(t.canvas, *t.c));
    assert(t.c->IsVisible());                            // o olho da própria camada não mudou
    assert(Composite(t.canvas) == Composite(empty));
    assert(t.canvas.SampleCompositedPixel(kProbe, kProbe) == t.canvas.PaperColor());   // conta-gotas

    t.a->SetVisible(true);
    assert(IsLayerEffectivelyVisible(t.canvas, *t.c));
    assert(Composite(t.canvas) == shown);
    assert(t.canvas.SampleCompositedPixel(kProbe, kProbe) == kInk);

    t.b->SetVisible(false);                              // o grupo do meio também vale
    assert(Composite(t.canvas) == Composite(empty));
}

void TestOpacityMultipliesAlongChain() {
    std::cout << "[2] a opacidade e o produto da cadeia de grupos\n";
    Tree t;
    t.a->SetOpacity(0.5f);
    t.b->SetOpacity(0.5f);
    assert(std::abs(ResolveEffectiveLayerState(t.canvas, *t.c).opacity - 0.25f) < 1e-6f);

    Canvas flat(kSize, kSize, 72);
    Layer* solo = flat.AddLayer("C").get();
    PaintBlock(*solo, kInk);
    solo->SetOpacity(0.25f);
    assert(Composite(t.canvas) == Composite(flat));

    // Um nível só continua como sempre: opacidade da camada × a da pasta-mãe.
    t.a->SetOpacity(1.0f);
    solo->SetOpacity(0.5f);
    assert(Composite(t.canvas) == Composite(flat));
}

void TestCycleDoesNotHang() {
    std::cout << "[3] ciclo entre pastas nao trava; cada pasta conta uma vez\n";
    Tree t;
    t.a->SetParentFolderId(t.b->Id());                   // A dentro de B e B dentro de A
    t.a->SetOpacity(0.5f);
    const EffectiveLayerState state = ResolveEffectiveLayerState(t.canvas, *t.c);
    assert(state.visible);
    assert(std::abs(state.opacity - 0.5f) < 1e-6f);      // A entra uma vez, não a cada volta
    (void)Composite(t.canvas);
    t.a->SetVisible(false);
    assert(!IsLayerEffectivelyVisible(t.canvas, *t.c));
}

void TestInsideFolder() {
    std::cout << "[4] dentro da pasta em qualquer profundidade\n";
    Tree t;
    assert(IsInsideFolder(t.canvas, *t.c, t.b->Id()));
    assert(IsInsideFolder(t.canvas, *t.c, t.a->Id()));
    assert(IsInsideFolder(t.canvas, *t.b, t.a->Id()));
    assert(!IsInsideFolder(t.canvas, *t.a, t.b->Id()));
    assert(!IsInsideFolder(t.canvas, *t.c, t.c->Id()));
    assert(!IsInsideFolder(t.canvas, *t.c, 0));
}

void TestGestureTargets() {
    std::cout << "[5] alvos do gesto: selecao do painel + conteudo de grupo, sem repetir\n";
    Tree t;                                              // camada 1 de fábrica, A, B, C
    Layer* base = t.canvas.GetLayer(0);
    Layer* d = t.canvas.AddLayer("D").get();             // dentro de A, fora de B
    d->SetParentFolderId(t.a->Id());
    Layer* lines = t.canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
    lines->SetParentFolderId(t.a->Id());
    Layer* loose = t.canvas.AddLayer("Solta").get();
    const auto index_of = [&](const Layer* l) { return static_cast<size_t>(t.canvas.FindLayerIndexById(l->Id())); };

    // Sem seleção: só a camada ativa, como sempre.
    t.canvas.SetActiveLayerIndex(index_of(loose));
    assert(CollectGestureTargets(t.canvas, {}) == std::vector<int>{loose->Id()});

    // Grupo ativo: tudo o que tem desenho lá dentro (Linework também), subgrupo incluído, de baixo para cima.
    t.canvas.SetActiveLayerIndex(index_of(t.a));
    assert((CollectGestureTargets(t.canvas, {}) == std::vector<int>{t.c->Id(), d->Id(), lines->Id()}));

    // Seleção do painel soma com o grupo, sem repetir quem já entrou pelo grupo.
    const std::vector<int> selected = {base->Id(), t.c->Id(), t.a->Id()};
    assert((CollectGestureTargets(t.canvas, selected) == std::vector<int>{base->Id(), t.c->Id(), d->Id(), lines->Id()}));

    // Oculta viaja junto; bloqueada fica; grupo bloqueado protege o que está dentro.
    d->SetVisible(false);
    assert((CollectGestureTargets(t.canvas, {}) == std::vector<int>{t.c->Id(), d->Id(), lines->Id()}));
    lines->SetLocked(true);
    d->SetLocked(true);
    assert(CollectGestureTargets(t.canvas, {}) == std::vector<int>{t.c->Id()});
    t.b->SetLocked(true);
    assert(CollectGestureTargets(t.canvas, {}).empty());

    // Bloqueada sozinha: nada a mover.
    t.canvas.SetActiveLayerIndex(index_of(lines));
    assert(CollectGestureTargets(t.canvas, {}).empty());
}

} // namespace

int main(int, char**) {
    TestHidingTopGroupHidesDescendants();
    TestOpacityMultipliesAlongChain();
    TestCycleDoesNotHang();
    TestInsideFolder();
    TestGestureTargets();
    std::cout << "OK\n";
    return 0;
}
