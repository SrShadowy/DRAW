// Contorno de grupo no Draw Coop: a cor e as configurações viajam no estado da árvore e num pedido
// de edição, como qualquer outra propriedade de camada.
#include "../src/core/canvas/canvas.hpp"
#include "../src/net/coop_layer_tree.hpp"

#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

Canvas MakeCanvas() {
    Canvas canvas(32, 32, 300.0);
    canvas.ClearLayers();
    const int folder_id = canvas.AddFolder("Grupo")->Id();
    canvas.AddLayer("Filha", LayerType::Raster)->SetParentFolderId(folder_id);
    return canvas;
}

BorderEffect Sample() {
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(Color32(220, 20, 20, 255));
    border.SetWidthPx(5);
    border.SetHardness(0.25);
    border.SetOpacity(0.75);
    return border;
}

} // namespace

int main(int, char**) {
    std::cout << "[1] Estado da árvore: contorno vai e volta\n";
    Canvas canvas = MakeCanvas();
    const BorderEffect border = Sample();
    canvas.GetLayer(0)->SetBorder(border);
    const Coop::Bytes bytes = Coop::Encode(Coop::LayerTreeMsg{1, Coop::CaptureTree(canvas)});
    const auto decoded = Coop::DecodeLayerTree(bytes);
    assert(decoded.has_value());
    Canvas replica(1, 1, 300.0);
    assert(Coop::ApplyTree(replica, decoded->nodes));
    assert(replica.GetLayer(0)->Border() == border);

    std::cout << "[2] Diferença de propriedades inclui o contorno\n";
    Coop::LayerTree before = Coop::CaptureTree(canvas);
    BorderEffect changed = border;
    changed.SetColor(Color32(0, 0, 255, 255));
    canvas.GetLayer(0)->SetBorder(changed);
    const Coop::LayerTree after = Coop::CaptureTree(canvas);
    const Coop::LayerEditRequestMsg request =
        Coop::DiffTree(before, after, [](int32_t) { return true; });
    bool sent = false;
    for (const Coop::LayerEdit& edit : request.edits) {
        if ((edit.fields & Coop::kEditBorder) != 0) {
            sent = true;
            assert(edit.value.border == changed);
        }
    }
    assert(sent);

    std::cout << "[3] Pasta isolada e o modo dela vão no estado e no pedido de edição\n";
    before = Coop::CaptureTree(canvas);
    canvas.GetLayer(0)->SetIsolated(true);
    canvas.GetLayer(0)->SetBlendMode(BlendMode::Multiply);
    const auto state = Coop::DecodeLayerTree(Coop::Encode(Coop::LayerTreeMsg{2, Coop::CaptureTree(canvas)}));
    assert(state && Coop::ApplyTree(replica, state->nodes) && replica.GetLayer(0)->IsolatesContent());
    const auto edit = Coop::DecodeLayerEditRequest(
        Coop::Encode(Coop::DiffTree(before, Coop::CaptureTree(canvas), [](int32_t) { return true; })));
    assert(edit && edit->edits.size() == 1 && edit->edits.front().fields == Coop::kEditBlend);
    Canvas host = MakeCanvas();
    Coop::ApplyLayerEdits(host, *edit, []() { return 0; });
    assert(host.GetLayer(0)->IsolatesContent() && host.GetLayer(0)->Mode() == BlendMode::Multiply);
    assert(!host.GetLayer(1)->IsolatesContent());

    std::cout << "CoopBorder: todos os testes passaram.\n";
    return 0;
}
