#include <iostream>
#include <cassert>
#include <memory>
#include <filesystem>
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/io/draw_io.hpp"

using namespace Draw;

namespace {

// Um traço que toca muitos ladrilhos: cada um volta
// e refaz com o próprio valor, inclusive o que nasceu e o que sumiu no traço.
void TestLargeStrokeHistory() {
    constexpr int kSide = 13;   // 169 ladrilhos
    Canvas canvas(kSide * Tile::SIZE, kSide * Tile::SIZE, 300.0);
    Layer& layer = *canvas.GetLayer(0);
    const auto value = [](int tx, int ty, int pass) {
        return Color32(static_cast<uint8_t>(tx * 7), static_cast<uint8_t>(ty * 11), static_cast<uint8_t>(pass * 90), 255);
    };
    const auto born = [](int tx, int ty) { return (tx + ty) % 5 == 0; };
    const auto gone = [](int tx, int ty) { return (tx + ty) % 5 == 1; };
    for (int ty = 0; ty < kSide; ++ty) {
        for (int tx = 0; tx < kSide; ++tx) {
            layer.Grid().RemoveTile(tx, ty);
            if (!born(tx, ty)) {
                layer.Grid().GetOrCreateTile(tx, ty)->Clear(value(tx, ty, 1));
            }
        }
    }
    HistoryManager history;
    {
        DocumentTransaction tx_all(canvas, history, "Traço grande");
        for (int ty = 0; ty < kSide; ++ty) {
            for (int tx = 0; tx < kSide; ++tx) {
                tx_all.TouchPixel(layer.Id(), tx * Tile::SIZE, ty * Tile::SIZE);
                if (gone(tx, ty)) {
                    layer.Grid().RemoveTile(tx, ty);
                } else {
                    layer.Grid().GetOrCreateTile(tx, ty)->Clear(value(tx, ty, 2));
                }
            }
        }
        tx_all.Commit();
    }
    const auto holds = [&](int pass) {
        for (int ty = 0; ty < kSide; ++ty) {
            for (int tx = 0; tx < kSide; ++tx) {
                const bool empty = pass == 1 ? born(tx, ty) : gone(tx, ty);
                const Tile* tile = layer.Grid().GetTile(tx, ty);
                const Color32 expected = empty ? Color32::Transparent() : value(tx, ty, pass);
                const Color32 first = tile ? tile->GetPixel(0, 0) : Color32::Transparent();
                const Color32 last = tile ? tile->GetPixel(Tile::SIZE - 1, Tile::SIZE - 1) : Color32::Transparent();
                if (!(first == expected) || !(last == expected)) {
                    return false;
                }
            }
        }
        return true;
    };
    assert(holds(2));
    assert(history.Undo(canvas) && holds(1));
    assert(history.Redo(canvas) && holds(2));
    assert(history.Undo(canvas) && holds(1));
    std::cout << "[0] Traço de " << kSide * kSide << " ladrilhos desfaz e refaz igual" << std::endl;
}

// O histórico divide os ladrilhos com a camada em vez de copiá-los: pintar por cima não pode mudar os
// passos guardados, e o retrato de um ladrilho já dividido não é uma cópia nova.
void TestHistorySharesTiles() {
    constexpr int kSteps = 3;
    Canvas canvas(Tile::SIZE, Tile::SIZE, 300.0);
    Layer& layer = *canvas.GetLayer(0);
    HistoryManager history;
    const uint64_t key = SparseGrid::MakeKey(0, 0);
    const auto shade = [](int step) { return Color32(static_cast<uint8_t>(step * 50), 10, 20, 255); };
    layer.Grid().GetOrCreateTile(0, 0)->Clear(shade(0));
    for (int step = 1; step <= kSteps; ++step) {
        DocumentTransaction tx(canvas, history, "Passo");
        tx.TouchTile(layer.Id(), key);
        layer.Grid().GetOrCreateTile(0, 0)->Clear(shade(step));
        tx.Commit();
        const HistoryItem& item = history.UndoItems().back();
        assert(item.new_tiles[0].second == layer.Grid().SharedTile(key));   // dividido, não copiado
        assert(layer.Grid().SnapshotTile(key) == item.new_tiles[0].second);
        if (step > 1) {   // o antes deste passo é o depois do anterior
            assert(item.old_tiles[0].second == history.UndoItems()[static_cast<size_t>(step) - 2].new_tiles[0].second);
        }
    }
    const auto now = [&] { return layer.Grid().GetPixel(5, 5); };
    for (int step = kSteps; step > 0; --step) {
        assert(now() == shade(step) && history.Undo(canvas) && now() == shade(step - 1));
    }
    for (int step = 1; step <= kSteps; ++step) {
        assert(history.Redo(canvas) && now() == shade(step));
    }
    // Fora do histórico também: a escrita direta copia, e desfazer e refazer devolvem o passo guardado.
    layer.Grid().SetPixel(5, 5, Color32(1, 2, 3, 255));
    assert(history.Undo(canvas) && history.Redo(canvas) && now() == shade(kSteps));
    std::cout << "[0b] Histórico divide os ladrilhos e pintar depois não muda os passos" << std::endl;
}

} // namespace

int main(int, char**) {
    std::cout << "=== Teste de Recuperação de Sessão e Histórico (Desfazer/Refazer) ===" << std::endl;
    TestLargeStrokeHistory();
    TestHistorySharesTiles();

    std::string temp_path = "test_recovery_session_temp.draw";

    // 1. Criar canvas de origem com múltiplas camadas e IDs não-triviais
    Canvas orig(800, 600, 300.0);
    orig.ClearLayers();

    auto l1 = std::make_shared<Layer>("Fundo", LayerType::Raster);
    l1->SetId(10);
    orig.InsertLayer(orig.LayerCount(), l1);

    auto l2 = std::make_shared<Layer>("Linhas", LayerType::Raster);
    l2->SetId(25);
    orig.InsertLayer(orig.LayerCount(), l2);

    auto f1 = std::make_shared<Layer>("Pasta Grupo", LayerType::Folder);
    f1->SetId(37);
    orig.InsertLayer(orig.LayerCount(), f1);

    auto l3 = std::make_shared<Layer>("Cores", LayerType::Raster);
    l3->SetId(42);
    l3->SetParentFolderId(37);
    orig.InsertLayer(orig.LayerCount(), l3);

    // Pintar pixels de teste
    Color32 red(255, 0, 0, 255);
    Color32 blue(0, 0, 255, 255);
    l2->Grid().SetPixel(150, 150, red);
    l3->Grid().SetPixel(200, 200, blue);

    // 2. Salvar como .draw (equivalente ao autosave snapshot)
    Status save_status = DrawIO::Save(temp_path, orig);
    assert(save_status == Status::Success);
    std::cout << "[1] Snapshot de autosave salvo com sucesso em " << temp_path << std::endl;

    // 3. Carregar em um novo canvas (equivalente à recuperação de sessão)
    Canvas recovered(100, 100, 72.0);
    Status load_status = DrawIO::Load(temp_path, recovered);
    assert(load_status == Status::Success);
    assert(recovered.LayerCount() == 4);
    std::cout << "[2] Documento recuperado com 4 camadas com sucesso" << std::endl;

    // 4. Validar integridade do mapa id_to_index_
    Layer* rec_fundo = recovered.FindLayerById(10);
    Layer* rec_linhas = recovered.FindLayerById(25);
    Layer* rec_grupo = recovered.FindLayerById(37);
    Layer* rec_cores = recovered.FindLayerById(42);

    assert(rec_fundo != nullptr && rec_fundo->Name() == "Fundo");
    assert(rec_linhas != nullptr && rec_linhas->Name() == "Linhas");
    assert(rec_grupo != nullptr && rec_grupo->Name() == "Pasta Grupo");
    assert(rec_cores != nullptr && rec_cores->Name() == "Cores");

    assert(recovered.FindLayerIndexById(10) == 0);
    assert(recovered.FindLayerIndexById(25) == 1);
    assert(recovered.FindLayerIndexById(37) == 2);
    assert(recovered.FindLayerIndexById(42) == 3);

    assert(recovered.NextLayerId() > 42);
    std::cout << "[3] Todas as camadas e IDs mapeados perfeitamente (NextLayerId = "
              << recovered.NextLayerId() << ")" << std::endl;

    // 5. Testar Transação e Desfazer/Refazer de Traço (TileChange) na folha recuperada
    HistoryManager history;
    recovered.SetActiveLayerIndex(1); // Linhas (ID 25)

    {
        DocumentTransaction tx(recovered, history, "Traço de Teste");
        tx.TouchPixel(25, 150, 150);

        Color32 green(0, 255, 0, 255);
        rec_linhas->Grid().SetPixel(150, 150, green);
        tx.Commit();
    }

    // Verificar que o pixel mudou para verde
    assert(rec_linhas->Grid().GetPixel(150, 150) == Color32(0, 255, 0, 255));
    assert(history.CanUndo());
    std::cout << "[4] Traço executado e registrado no histórico" << std::endl;

    // Desfazer (Undo)
    bool undo_ok = history.Undo(recovered);
    assert(undo_ok);
    assert(rec_linhas->Grid().GetPixel(150, 150) == red);
    assert(history.CanRedo());
    std::cout << "[5] Desfazer restaurou o pixel original com precisão perfeita (Vermelho)" << std::endl;

    // Refazer (Redo)
    bool redo_ok = history.Redo(recovered);
    assert(redo_ok);
    assert(rec_linhas->Grid().GetPixel(150, 150) == Color32(0, 255, 0, 255));
    std::cout << "[6] Refazer reaplicou o traço modificado com sucesso (Verde)" << std::endl;

    // 6. Testar Desfazer/Refazer de Propriedade de Camada (Opacidade)
    float old_op = rec_linhas->Opacity();
    float new_op = 0.45f;
    rec_linhas->SetOpacity(new_op);
    history.RecordOpacity(25, old_op, new_op);

    assert(rec_linhas->Opacity() == new_op);
    assert(history.Undo(recovered));
    assert(rec_linhas->Opacity() == old_op);
    std::cout << "[7] Desfazer de opacidade na folha recuperada aprovado" << std::endl;

    assert(history.Redo(recovered));
    assert(rec_linhas->Opacity() == new_op);
    std::cout << "[8] Refazer de opacidade na folha recuperada aprovado" << std::endl;

    // 7. Testar Desfazer/Refazer de Criação de Nova Camada
    int new_layer_id = recovered.NextLayerId();
    auto extra_layer = std::make_shared<Layer>("Camada Adicional", LayerType::Raster);
    extra_layer->SetId(new_layer_id);
    recovered.InsertLayer(recovered.LayerCount(), extra_layer);
    history.RecordAddLayer(recovered.LayerCount() - 1, extra_layer);

    assert(recovered.FindLayerById(new_layer_id) != nullptr);
    assert(history.Undo(recovered));
    assert(recovered.FindLayerById(new_layer_id) == nullptr);
    std::cout << "[9] Desfazer de adição de camada na folha recuperada aprovado" << std::endl;

    assert(history.Redo(recovered));
    assert(recovered.FindLayerById(new_layer_id) != nullptr);
    std::cout << "[10] Refazer de adição de camada na folha recuperada aprovado" << std::endl;

    // Limpeza
    std::filesystem::remove(temp_path);
    std::cout << "\n========================================================" << std::endl;
    std::cout << " TODOS OS TESTES DE HISTÓRICO EM FOLHA RECUPERADA PASSARAM! " << std::endl;
    std::cout << "========================================================" << std::endl;
    return 0;
}
