#include <QApplication>
#include <QLabel>
#include <QImage>
#include <QClipboard>
#include <QThreadPool>
#include <iostream>
#include <cassert>

#include "ui/layers/layer_thumbnail_service.hpp"
#include "ui/layers/layer_clipboard.hpp"
#include "core/canvas/canvas.hpp"
#include "core/layers/layer.hpp"

using namespace Draw;

namespace {

// Um bloco, não um pixel: um pixel só some na redução para a miniatura e não prova nada.
void PaintBlock(Layer& layer, Color32 color) {
    constexpr int kBlockPx = 200;
    constexpr int kStartPx = 400;
    for (int y = kStartPx; y < kStartPx + kBlockPx; ++y) {
        for (int x = kStartPx; x < kStartPx + kBlockPx; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    std::cout << "=== Teste Unitário: LayerThumbnailService ===" << std::endl;

    // Teste 1: Camada recém-criada vazia exibe checkerboard limpo
    {
        Canvas canvas(1920, 1080);
        Layer* layer = canvas.GetLayer(0);
        assert(layer != nullptr);

        QLabel label;
        LayerThumbnailService::UpdateThumbnail(&label, &canvas, layer);
        QImage img_empty = label.pixmap().toImage();
        assert(!img_empty.isNull());

        std::cout << "[Teste 1] Camada vazia exibe miniatura base limpa: SUCESSO!" << std::endl;

        // Teste 2: Desenho na camada reflete na miniatura
        PaintBlock(*layer, Color32(255, 0, 0, 255));
        layer->BumpRevision();

        LayerThumbnailService::UpdateThumbnail(&label, &canvas, layer);
        QImage img_stroke = label.pixmap().toImage();
        assert(img_stroke != img_empty);

        std::cout << "[Teste 2] Pincelada vermelha reflete na miniatura: SUCESSO!" << std::endl;

        // Teste 3: Apagar pixels reverte imediatamente para checkerboard limpo
        layer->Grid().Clear();
        layer->BumpRevision();

        LayerThumbnailService::UpdateThumbnail(&label, &canvas, layer);
        QImage img_cleared = label.pixmap().toImage();
        assert(img_cleared == img_empty);

        std::cout << "[Teste 3] Apagar conteúdo reverte imediatamente para limpo: SUCESSO!" << std::endl;
    }

    // Teste 4: Isolamento de cache entre documentos (evita vazamento de mesmo Layer ID)
    {
        LayerThumbnailService::ClearCache();

        Canvas doc1(1920, 1080);
        Canvas doc2(1920, 1080);

        Layer* l1 = doc1.GetLayer(0); // ID 1 em doc1
        Layer* l2 = doc2.GetLayer(0); // ID 1 em doc2
        assert(l1->Id() == l2->Id());

        // Pinta em l1
        PaintBlock(*l1, Color32(0, 0, 255, 255));
        l1->BumpRevision();

        QLabel lbl1, lbl2;
        LayerThumbnailService::UpdateThumbnail(&lbl1, &doc1, l1);
        LayerThumbnailService::UpdateThumbnail(&lbl2, &doc2, l2);

        QImage img1 = lbl1.pixmap().toImage();
        QImage img2 = lbl2.pixmap().toImage();

        assert(img1 != img2); // l2 NÃO pode pegar a miniatura de l1 mesmo com mesmo layer_id

        std::cout << "[Teste 4] Isolamento entre documentos com IDs idênticos: SUCESSO!" << std::endl;
    }

    // Teste 5: Copiar e colar imagem, apagar e copiar/colar camada vazia
    {
        LayerThumbnailService::ClearCache();
        Canvas canvas(1920, 1080);

        // Cria imagem externa no clipboard
        QImage ext_img(100, 100, QImage::Format_ARGB32_Premultiplied);
        ext_img.fill(qRgba(0, 255, 0, 255));
        QGuiApplication::clipboard()->setImage(ext_img);

        bool paste_ok = LayerClipboard::Paste(canvas);
        assert(paste_ok);
        assert(canvas.LayerCount() == 2);

        Layer* pasted_img_layer = canvas.GetLayer(1);
        QLabel lbl_pasted;
        LayerThumbnailService::UpdateThumbnail(&lbl_pasted, &canvas, pasted_img_layer);
        QImage img_pasted = lbl_pasted.pixmap().toImage();

        // Apaga o conteúdo da camada
        pasted_img_layer->Grid().Clear();
        pasted_img_layer->BumpRevision();

        LayerThumbnailService::UpdateThumbnail(&lbl_pasted, &canvas, pasted_img_layer);
        QImage img_after_clear = lbl_pasted.pixmap().toImage();

        // Camada 0 continua vazia
        Layer* empty_layer = canvas.GetLayer(0);
        QLabel lbl_empty;
        LayerThumbnailService::UpdateThumbnail(&lbl_empty, &canvas, empty_layer);
        QImage img_empty = lbl_empty.pixmap().toImage();

        assert(img_after_clear == img_empty);

        // Copia e cola camada vazia
        canvas.SetActiveLayerIndex(0);
        LayerClipboard::Copy(canvas);
        LayerClipboard::Paste(canvas);
        assert(canvas.LayerCount() == 3);

        Layer* pasted_empty_layer = canvas.GetLayer(2);
        QLabel lbl_pasted_empty;
        LayerThumbnailService::UpdateThumbnail(&lbl_pasted_empty, &canvas, pasted_empty_layer);
        QImage img_pasted_empty = lbl_pasted_empty.pixmap().toImage();

        // A camada colada vazia NÃO pode apresentar a imagem verde anterior!
        assert(img_pasted_empty == img_empty);
        assert(img_pasted_empty != img_pasted);

        std::cout << "[Teste 5] Copiar/colar camada vazia após apagar imagem não vaza miniatura: SUCESSO!" << std::endl;
    }

    // Teste 6: UpdateThumbnailAsync produz resultado idêntico ao síncrono, respeita invalidação e sobrevive à destruição do QLabel
    {
        LayerThumbnailService::ClearCache();

        Canvas canvas(1024, 1024);
        Layer* layer = canvas.GetLayer(0);
        assert(layer != nullptr);
        for (int y = 256; y < 512; ++y) {
            for (int x = 256; x < 512; ++x) {
                layer->Grid().SetPixel(x, y, Color32(40, 120, 240, 255));
            }
        }
        layer->BumpRevision();

        QLabel sync_label;
        LayerThumbnailService::UpdateThumbnail(&sync_label, &canvas, layer);
        const QImage expected = sync_label.pixmap().toImage();
        assert(!expected.isNull());

        LayerThumbnailService::ClearCache();
        QLabel async_label;
        LayerThumbnailService::UpdateThumbnailAsync(&async_label, &canvas, layer);
        assert(QThreadPool::globalInstance()->waitForDone(5000));
        QApplication::processEvents();
        assert(async_label.pixmap().toImage() == expected);

        // Destruição do QLabel em voo não pode causar falha ou uso pós-liberação
        LayerThumbnailService::ClearCache();
        auto* transient_label = new QLabel();
        LayerThumbnailService::UpdateThumbnailAsync(transient_label, &canvas, layer);
        delete transient_label;
        assert(QThreadPool::globalInstance()->waitForDone(5000));
        QApplication::processEvents();

        // Invalidação enquanto tarefa assíncrona executa não deve gravar miniatura obsoleta no rótulo
        LayerThumbnailService::ClearCache();
        QLabel stale_label;
        LayerThumbnailService::UpdateThumbnailAsync(&stale_label, &canvas, layer);
        const QImage placeholder_img = stale_label.pixmap().toImage();
        LayerThumbnailService::InvalidateCache(layer->Id());
        assert(QThreadPool::globalInstance()->waitForDone(5000));
        QApplication::processEvents();
        assert(stale_label.pixmap().toImage() == placeholder_img);

        std::cout << "[Teste 6] UpdateThumbnailAsync, cancelamento e destruição segura de QLabel: SUCESSO!" << std::endl;
    }

    // Teste 7: a tarefa assíncrona divide os ladrilhos com a camada (não copia pixel), mostra o estado
    // do instante do pedido mesmo se a camada for pintada logo depois, e solta os ladrilhos na thread
    // da interface quando o resultado chega.
    {
        LayerThumbnailService::ClearCache();

        constexpr int kTile = 1;                 // ladrilho (1, 1) do canvas
        constexpr int kFirst = 256;
        constexpr int kLast = 512;
        const Color32 before_color(40, 120, 240, 255);
        const Color32 after_color(240, 60, 30, 255);
        Canvas canvas(1024, 1024);
        Layer* layer = canvas.GetLayer(0);
        const SparseGrid& grid = layer->Grid();
        const auto fill = [layer](Color32 color) {
            for (int y = kFirst; y < kLast; ++y) {
                for (int x = kFirst; x < kLast; ++x) {
                    layer->Grid().SetPixel(x, y, color);
                }
            }
            layer->BumpRevision();
        };
        fill(before_color);

        QLabel sync_label;
        LayerThumbnailService::UpdateThumbnail(&sync_label, &canvas, layer);
        const QImage expected_before = sync_label.pixmap().toImage();
        LayerThumbnailService::ClearCache();

        // Pedido e, em seguida, pintura por cima: a camada escreve numa cópia do ladrilho.
        const Tile* shared_tile = grid.GetTile(kTile, kTile);
        QLabel async_label;
        LayerThumbnailService::UpdateThumbnailAsync(&async_label, &canvas, layer);
        fill(after_color);
        assert(grid.GetTile(kTile, kTile) != shared_tile);
        assert(QThreadPool::globalInstance()->waitForDone(5000));

        // A tarefa terminou, mas o resultado ainda não foi entregue: os ladrilhos seguem com ela.
        const Tile* still_shared = grid.GetTile(kTile, kTile);
        QLabel second_label;
        LayerThumbnailService::UpdateThumbnailAsync(&second_label, &canvas, layer);
        assert(QThreadPool::globalInstance()->waitForDone(5000));
        layer->Grid().SetPixel(kFirst, kFirst, before_color);
        assert(grid.GetTile(kTile, kTile) != still_shared);

        QApplication::processEvents();
        assert(async_label.pixmap().toImage() == expected_before);

        // Resultado entregue: a camada voltou a ser a única dona e escreve no próprio ladrilho.
        const Tile* own_tile = grid.GetTile(kTile, kTile);
        layer->Grid().SetPixel(kFirst, kFirst, after_color);
        assert(grid.GetTile(kTile, kTile) == own_tile);
        layer->BumpRevision();

        LayerThumbnailService::UpdateThumbnail(&sync_label, &canvas, layer);
        assert(sync_label.pixmap().toImage() != expected_before);
        (void)shared_tile;
        (void)still_shared;
        (void)own_tile;

        std::cout << "[Teste 7] Miniatura assíncrona divide os ladrilhos e mostra o estado do pedido: SUCESSO!" << std::endl;
    }

    std::cout << "=============================================" << std::endl;
    std::cout << " TODOS OS TESTES DE MINIATURA PASSARAM (7/7)!" << std::endl;
    std::cout << "=============================================" << std::endl;
    return 0;
}
