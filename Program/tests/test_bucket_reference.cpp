// F23c — camada de referência (desfazer, .draw, coop) e origem da detecção do balde.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/net/coop_layer_tree.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/tools/selection_tool.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kInk(0, 0, 0, 255);
const Color32 kRed(220, 30, 30, 255);

// Camada 0 = cor (vazia), camada 1 = linha: anel preto de 4 px em volta de um vão [20, 40)². A cor fica
// ativa, como no uso real (pintar embaixo da linha).
Canvas MakeLineAndColor() {
    Canvas canvas(64, 64, 300.0);
    canvas.ActiveLayer()->SetName("Cor");
    canvas.AddLayer("Linha", LayerType::Raster);
    Layer* line = canvas.ActiveLayer();
    for (int y = 16; y < 44; ++y) {
        for (int x = 16; x < 44; ++x) {
            const bool hole = (x >= 20 && x < 40 && y >= 20 && y < 40);
            if (!hole) {
                line->Grid().SetPixel(x, y, kInk);
            }
        }
    }
    canvas.SetActiveLayerIndex(0);
    return canvas;
}

int CountColor(Canvas& canvas, size_t layer_index, Color32 color) {
    int count = 0;
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = 0; x < canvas.Width(); ++x) {
            count += (canvas.GetLayer(layer_index)->Grid().GetPixel(x, y) == color) ? 1 : 0;
        }
    }
    return count;
}

void TestReferenceMark() {
    std::cout << "[Teste 1] Marca de referencia: desfazer, copia e .draw\n";
    Canvas canvas = MakeLineAndColor();
    Layer* line = canvas.GetLayer(1);
    HistoryManager history;
    history.RecordReference(line->Id(), false, true);
    line->SetReference(true);
    assert(history.Undo(canvas) && !line->IsReference());
    assert(history.Redo(canvas) && line->IsReference());
    assert(line->Clone()->IsReference());

    line->SetLockTransparency(true);
    std::vector<uint8_t> bytes;
    assert(DrawIO::SaveToBuffer(canvas, bytes) == Status::Success);
    Canvas loaded(1, 1, 300.0);
    assert(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), loaded) == Status::Success);
    const Layer* loaded_line = loaded.FindLayerById(line->Id());
    const Layer* loaded_color = loaded.FindLayerById(canvas.GetLayer(0)->Id());
    assert(loaded_line && loaded_line->IsReference() && loaded_line->IsLockTransparency());
    assert(loaded_color && !loaded_color->IsReference());
}

void TestCoopReference() {
    std::cout << "[Teste 2] Marca de referencia no coop\n";
    Canvas local = MakeLineAndColor();
    Canvas remote = MakeLineAndColor();
    const Coop::LayerTree before = Coop::CaptureTree(local);
    local.GetLayer(1)->SetReference(true);
    const Coop::LayerTree after = Coop::CaptureTree(local);

    const Coop::LayerEditRequestMsg request = Coop::DiffTree(before, after, [](int32_t) { return true; });
    assert(request.edits.size() == 1 && (request.edits[0].fields & Coop::kEditReference) != 0);
    const auto decoded = Coop::DecodeLayerEditRequest(Coop::Encode(request));
    assert(decoded.has_value());
    assert(!Coop::ValidateLayerEdits(remote, *decoded, [](int32_t) { return true; }, true).has_value());
    Coop::ApplyLayerEdits(remote, *decoded, []() { return 0; });
    assert(remote.GetLayer(1)->IsReference() && !remote.GetLayer(0)->IsReference());

    // Árvore inteira (entrada na sala) também leva a marca.
    Coop::LayerTreeMsg tree;
    tree.nodes = after;
    const auto tree_back = Coop::DecodeLayerTree(Coop::Encode(tree));
    assert(tree_back.has_value() && tree_back->nodes == after);
    Canvas joiner = MakeLineAndColor();
    assert(Coop::ApplyTree(joiner, tree_back->nodes));
    assert(joiner.GetLayer(1)->IsReference());
}

void TestDetectionSources() {
    std::cout << "[Teste 3] Origem da deteccao: camada atual, visiveis, referencia\n";
    BucketSettings options;

    // Camada atual (padrão): a camada de cor está vazia, o balde enche tudo.
    Canvas current = MakeLineAndColor();
    BucketTool::Fill(current, 30, 30, kRed, options);
    assert(CountColor(current, 0, kRed) == 64 * 64);

    // Referência sem nenhuma camada marcada = camada atual.
    Canvas unmarked = MakeLineAndColor();
    options.source = BucketSource::ReferenceLayers;
    BucketTool::Fill(unmarked, 30, 30, kRed, options);
    assert(CountColor(unmarked, 0, kRed) == 64 * 64);

    // Referência marcada e todas as visíveis: para na linha, escreve só na camada de cor.
    for (BucketSource source : {BucketSource::ReferenceLayers, BucketSource::AllVisible}) {
        Canvas canvas = MakeLineAndColor();
        canvas.GetLayer(1)->SetReference(true);
        options.source = source;
        BucketTool::Fill(canvas, 30, 30, kRed, options);
        assert(CountColor(canvas, 0, kRed) == 20 * 20);
        assert(CountColor(canvas, 1, kInk) == 28 * 28 - 20 * 20);   // linha intacta
        assert(canvas.GetLayer(0)->Grid().GetPixel(19, 30) == Color32::Transparent());
    }

    // Expandir passa por baixo da linha (na camada de cor), sem tocar na linha.
    Canvas expanded = MakeLineAndColor();
    expanded.GetLayer(1)->SetReference(true);
    options.source = BucketSource::ReferenceLayers;
    options.expand_px = 2;
    BucketTool::Fill(expanded, 30, 30, kRed, options);
    assert(expanded.GetLayer(0)->Grid().GetPixel(18, 30) == kRed);
    assert(expanded.GetLayer(0)->Grid().GetPixel(17, 30) == Color32::Transparent());
    assert(CountColor(expanded, 1, kInk) == 28 * 28 - 20 * 20);

    // Clique na própria linha com origem "referência": a região é a linha (anel), não o vão.
    Canvas on_line = MakeLineAndColor();
    on_line.GetLayer(1)->SetReference(true);
    options.expand_px = 0;
    BucketTool::Fill(on_line, 17, 17, kRed, options);
    assert(CountColor(on_line, 0, kRed) == 28 * 28 - 20 * 20);
}

// Anel de linha de 2 px em [10, 50)², com uma abertura de 4 px no topo (x 28..31).
Canvas MakeRingWithGap() {
    Canvas canvas(64, 64, 300.0);
    for (int y = 10; y < 50; ++y) {
        for (int x = 10; x < 50; ++x) {
            const bool ring = (x < 12 || x >= 48 || y < 12 || y >= 48);
            const bool gap = (y < 12 && x >= 28 && x < 32);
            if (ring && !gap) {
                canvas.ActiveLayer()->Grid().SetPixel(x, y, kInk);
            }
        }
    }
    return canvas;
}

bool Red(Canvas& canvas, int x, int y) {
    return canvas.ActiveLayer()->Grid().GetPixel(x, y) == kRed;
}

void TestGapClosing() {
    std::cout << "[Teste 4] Fechar vaos\n";
    BucketSettings options;

    Canvas leak = MakeRingWithGap();
    BucketTool::Fill(leak, 30, 30, kRed, options);
    assert(Red(leak, 2, 2));   // sem fechar vãos, vaza pela abertura

    Canvas closed = MakeRingWithGap();
    options.gap_close_px = 6;
    BucketTool::Fill(closed, 30, 30, kRed, options);
    assert(!Red(closed, 2, 2) && !Red(closed, 30, 5));        // não vaza
    assert(Red(closed, 12, 30) && Red(closed, 47, 47));        // encosta na linha por dentro, até o canto
    assert(!Red(closed, 9, 30) && !Red(closed, 50, 30));       // não atravessa a linha de 2 px
    assert(closed.ActiveLayer()->Grid().GetPixel(10, 30) == kInk);

    Canvas too_small = MakeRingWithGap();
    options.gap_close_px = 2;
    BucketTool::Fill(too_small, 30, 30, kRed, options);
    assert(Red(too_small, 2, 2));   // abertura maior que o vão escolhido: vaza

    // Clique num trecho mais estreito que o vão (a própria linha): flood normal, enche a linha.
    Canvas on_line = MakeRingWithGap();
    options.gap_close_px = 6;
    BucketTool::Fill(on_line, 10, 30, kRed, options);
    assert(Red(on_line, 10, 30) && Red(on_line, 49, 49) && !Red(on_line, 30, 30));
}

int CountSelected(const Canvas& canvas) {
    int count = 0;
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = 0; x < canvas.Width(); ++x) {
            count += canvas.GetSelection().IsSelected(x, y) ? 1 : 0;
        }
    }
    return count;
}

void Wand(Canvas& canvas, int x, int y, const BucketSettings& options,
          SelectionCombineMode mode = SelectionCombineMode::Replace) {
    SelectionTool tool;
    tool.Begin(ToolId::SelectWand, Vec2(x, y), canvas, options, mode);
}

void TestWand() {
    std::cout << "[Teste 5] Varinha com a deteccao do balde\n";
    BucketSettings options;

    // Origem referência: a camada de cor (ativa) está vazia, mas a varinha pega o vão da linha.
    Canvas reference = MakeLineAndColor();
    reference.GetLayer(1)->SetReference(true);
    options.source = BucketSource::ReferenceLayers;
    Wand(reference, 30, 30, options);
    assert(CountSelected(reference) == 20 * 20);
    assert(CountColor(reference, 0, kRed) == 0);   // selecionar não pinta

    // Expandir cresce a seleção (por baixo da linha); camada bloqueada não impede selecionar.
    Canvas grown = MakeLineAndColor();
    grown.GetLayer(1)->SetReference(true);
    grown.GetLayer(0)->SetLocked(true);
    options.expand_px = 2;
    Wand(grown, 30, 30, options);
    assert(grown.GetSelection().IsSelected(18, 30) && !grown.GetSelection().IsSelected(17, 30));

    // Fechar vãos: o anel com abertura não vaza; Shift (somar) junta à seleção que já havia.
    Canvas ring = MakeRingWithGap();
    BucketSettings gap;
    gap.gap_close_px = 6;
    Wand(ring, 30, 30, gap);
    assert(ring.GetSelection().IsSelected(30, 30) && !ring.GetSelection().IsSelected(2, 2));
    const int inside = CountSelected(ring);
    Wand(ring, 2, 2, BucketSettings{}, SelectionCombineMode::Add);
    assert(ring.GetSelection().IsSelected(2, 2) && CountSelected(ring) > inside);
}

void TestWandDefaultSource() {
    std::cout << "[Teste 6] Varinha: padrao todas as visiveis x camada atual\n";
    // A camada ativa (Cor) está vazia; a linha está noutra camada visível. O padrão da varinha
    // precisa atravessar as visíveis e parar na linha; "camada atual" seleciona o vazio inteiro.
    BucketSettings defaults = DefaultWandSettings();
    assert(defaults.source == BucketSource::AllVisible);

    Canvas visible = MakeLineAndColor();
    Wand(visible, 30, 30, defaults);
    assert(CountSelected(visible) == 20 * 20);

    Canvas current_only = MakeLineAndColor();
    BucketSettings current_layer;
    current_layer.source = BucketSource::CurrentLayer;
    Wand(current_only, 30, 30, current_layer);
    assert(CountSelected(current_only) == 64 * 64);

    // Camada ativa oculta: "todas as visíveis" ainda vê a linha; "camada atual" não vê nada.
    Canvas hidden_active = MakeLineAndColor();
    hidden_active.GetLayer(0)->SetVisible(false);
    Wand(hidden_active, 30, 30, defaults);
    assert(CountSelected(hidden_active) == 20 * 20);

    Canvas hidden_current = MakeLineAndColor();
    hidden_current.GetLayer(0)->SetVisible(false);
    Wand(hidden_current, 30, 30, current_layer);
    // Clique inválido não cria seleção (IsSelected sem seleção = tudo, por isso HasSelection).
    assert(!hidden_current.GetSelection().HasSelection());
}

void DrawLine(Canvas& canvas, double x0, double y0, double x1, double y1) {
    constexpr int kSteps = 2000;
    for (int i = 0; i <= kSteps; ++i) {
        const int x = static_cast<int>(x0 + (x1 - x0) * i / kSteps);
        const int y = static_cast<int>(y0 + (y1 - y0) * i / kSteps);
        for (int j = 0; j < 9; ++j) {   // 3 px de grossura
            canvas.ActiveLayer()->Grid().SetPixel(x + j % 3, y + j / 3, kInk);
        }
    }
}

// Fechar vãos não pode depender de onde se clica dentro da forma, nem deixar as pontas sem tinta.
void TestGapClosingAnywhere() {
    std::cout << "[Teste 7] Fechar vaos: qualquer clique dentro da forma pinta ela toda e nao vaza\n";
    constexpr int kSide = 300;
    Canvas canvas(kSide, kSide, 300.0);
    DrawLine(canvas, 30, 260, 120, 260);
    DrawLine(canvas, 135, 260, 230, 260);   // abertura de 12 px na base
    DrawLine(canvas, 230, 260, 50, 30);     // ponta fina em cima
    DrawLine(canvas, 50, 30, 30, 260);
    BucketSettings options;
    options.source = BucketSource::CurrentLayer;
    options.gap_close_px = 16;

    const FillMask whole = BucketTool::DetectRegion(canvas, 90, 200, options);
    assert(whole.Get(90, 200) && !whole.Get(5, 5) && !whole.Get(128, 275));
    assert(whole.Get(54, 45));   // a ponta, onde o disco do vão não cabe
    int clicks = 0;
    for (int y = 0; y < kSide; y += 3) {
        for (int x = 0; x < kSide; x += 3) {
            if (!whole.Get(x, y) || y >= 260) {
                continue;
            }
            const FillMask region = BucketTool::DetectRegion(canvas, x, y, options);
            assert(region.Get(x, y) && !region.Get(5, 5) && !region.Get(128, 275));
            ++clicks;
        }
    }
    assert(clicks > 1000);
    const FillMask outside = BucketTool::DetectRegion(canvas, 128, 268, options);   // fora, na boca da abertura
    assert(outside.Get(5, 5) && !outside.Get(90, 200));

    std::cout << "[Teste 8] Fechar vaos num lugar mais estreito que o vao\n";
    Canvas strip(kSide, kSide, 300.0);
    DrawLine(strip, 30, 100, 140, 100);
    DrawLine(strip, 150, 100, 270, 100);   // abertura de 7 px
    DrawLine(strip, 30, 115, 270, 115);
    DrawLine(strip, 30, 100, 30, 115);
    DrawLine(strip, 270, 100, 270, 115);
    for (const int gap : {16, kMaxBucketGapPx}) {
        options.gap_close_px = gap;
        for (const int x : {35, 90, 146, 260}) {
            const FillMask region = BucketTool::DetectRegion(strip, x, 109, options);
            assert(region.Get(40, 109) && region.Get(265, 109) && !region.Get(5, 5));
        }
        // Trocar a cor da linha com o vão ligado: a linha inteira, e só ela.
        const FillMask line = BucketTool::DetectRegion(strip, 60, 101, options);
        assert(line.Get(31, 110) && line.Get(271, 110) && line.Get(200, 116) && !line.Get(60, 109));
    }
}

} // namespace

int main(int, char**) {
    TestReferenceMark();
    TestCoopReference();
    TestDetectionSources();
    TestGapClosing();
    TestWand();
    TestWandDefaultSource();
    TestGapClosingAnywhere();
    std::cout << "OK\n";
    return 0;
}
