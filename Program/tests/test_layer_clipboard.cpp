#include "../src/ui/layers/layer_clipboard.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/tools/transform_tool.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QImage>
#include <iostream>
#include <cassert>

using namespace Draw;

int main(int argc, char* argv[]) {
    // Inicia aplicação Qt headless para habilitar QClipboard
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    std::cout << "=== Teste Unitário: LayerClipboard (Ctrl+C / Ctrl+V) ===" << std::endl;

    // Teste 1: Copiar e Colar Camada na Mesma Folha (Canvas A -> Canvas A)
    {
        Canvas canvasA(800, 600);
        Layer* layer1 = canvasA.ActiveLayer();
        assert(layer1 != nullptr);
        layer1->SetName("Camada Pintada");
        layer1->SetOpacity(0.75f);
        layer1->SetBlendMode(BlendMode::Multiply);
        layer1->Grid().SetPixel(100, 100, Color32(200, 50, 50, 255));
        layer1->Grid().SetPixel(200, 200, Color32(50, 200, 50, 255));

        assert(canvasA.LayerCount() == 1);

        bool copy_ok = LayerClipboard::Copy(canvasA);
        assert(copy_ok);
        assert(LayerClipboard::CanPaste());

        bool paste_ok = LayerClipboard::Paste(canvasA, nullptr);
        assert(paste_ok);
        assert(canvasA.LayerCount() == 2);

        Layer* pasted = canvasA.ActiveLayer();
        assert(pasted != nullptr);
        assert(pasted->Id() != layer1->Id()); // Novo ID único
        assert(pasted->Opacity() == 0.75f);
        assert(pasted->Mode() == BlendMode::Multiply);
        assert(pasted->Grid().GetPixel(100, 100) == Color32(200, 50, 50, 255));
        assert(pasted->Grid().GetPixel(200, 200) == Color32(50, 200, 50, 255));

        std::cout << "[Teste 1] Copiar e colar na mesma folha: SUCESSO!" << std::endl;
    }

    // Teste 2: Copiar de uma Folha e Colar em Outra Folha (Canvas A -> Canvas B com dimensões diferentes)
    {
        Canvas canvasA(800, 600);
        Layer* layerA = canvasA.ActiveLayer();
        layerA->SetName("Personagem");
        layerA->Grid().SetPixel(50, 50, Color32(10, 20, 30, 255));
        LayerClipboard::Copy(canvasA);

        Canvas canvasB(1920, 1080);
        assert(canvasB.LayerCount() == 1);
        bool paste_ok = LayerClipboard::Paste(canvasB, nullptr);
        assert(paste_ok);
        assert(canvasB.LayerCount() == 2);

        Layer* pastedB = canvasB.ActiveLayer();
        assert(pastedB != nullptr);
        assert(pastedB->Grid().GetPixel(50, 50) == Color32(10, 20, 30, 255));

        std::cout << "[Teste 2] Copiar e colar entre folhas distintas: SUCESSO!" << std::endl;
    }

    // Teste 3: Copiar com Seleção Ativa
    {
        Canvas canvasA(400, 400);
        Layer* layerA = canvasA.ActiveLayer();
        // Desenha pixels dentro e fora da seleção
        layerA->Grid().SetPixel(50, 50, Color32(255, 0, 0, 255));   // Dentro
        layerA->Grid().SetPixel(350, 350, Color32(0, 255, 0, 255)); // Fora

        // Cria seleção retangular [0, 0, 100, 100]
        canvasA.GetSelection().SelectRect(RectI(0, 0, 100, 100));

        LayerClipboard::Copy(canvasA);

        Canvas canvasB(400, 400);
        LayerClipboard::Paste(canvasB, nullptr);

        Layer* pasted = canvasB.ActiveLayer();
        assert(pasted != nullptr);
        assert(pasted->Grid().GetPixel(50, 50) == Color32(255, 0, 0, 255));
        // Pixel fora da seleção NÃO deve existir na camada colada
        assert(pasted->Grid().GetPixel(350, 350).a == 0);

        std::cout << "[Teste 3] Copiar e colar com seleção ativa: SUCESSO!" << std::endl;
    }

    // Teste 4: Colar Imagem Vinda de Outro Programa Aberto (via QClipboard do sistema)
    {
        // Simula outro programa copiando uma imagem de 64x64 para a área de transferência do SO
        QImage ext_img(64, 64, QImage::Format_ARGB32);
        ext_img.fill(qRgba(120, 180, 240, 255));

        // Define no clipboard do sistema SEM formato interno do DRAW
        auto* mime = new QMimeData();
        mime->setImageData(ext_img);
        QGuiApplication::clipboard()->setMimeData(mime);

        // Limpa cache interno para simular cópia feita fora do DRAW
        LayerClipboard::Clear();

        Canvas canvas(500, 500);
        assert(canvas.LayerCount() == 1);

        bool paste_ok = LayerClipboard::Paste(canvas, nullptr);
        assert(paste_ok);
        assert(canvas.LayerCount() == 2);

        Layer* pasted = canvas.ActiveLayer();
        assert(pasted != nullptr);
        assert(pasted->Name() == "Imagem Colada");

        // Verifica que a imagem colada foi centralizada no canvas (500x500):
        // ox = (500 - 64)/2 = 218, oy = (500 - 64)/2 = 218
        Color32 center_px = pasted->Grid().GetPixel(218 + 32, 218 + 32);
        assert(center_px.a == 255);
        assert(center_px.r == 120 && center_px.g == 180 && center_px.b == 240);

        std::cout << "[Teste 4] Colar imagem externa de outro programa: SUCESSO!" << std::endl;
    }

    // Teste 5: Colagem de Imagem Maior que o Canvas SEM Corte de Pixels (Coordenadas Negativas e Além do Limite)
    {
        // Canvas pequeno (200x200), imagem colada grande (400x400)
        QImage big_img(400, 400, QImage::Format_ARGB32);
        big_img.fill(qRgba(10, 20, 30, 255));
        // Pixel no canto superior esquerdo da imagem (10, 10)
        big_img.setPixelColor(10, 10, QColor(255, 0, 0, 255));
        // Pixel no canto inferior direito da imagem (390, 390)
        big_img.setPixelColor(390, 390, QColor(0, 255, 0, 255));

        auto* mime = new QMimeData();
        mime->setImageData(big_img);
        QGuiApplication::clipboard()->setMimeData(mime);
        LayerClipboard::Clear();

        Canvas canvas(200, 200);
        bool paste_ok = LayerClipboard::Paste(canvas, nullptr);
        assert(paste_ok);

        Layer* pasted = canvas.ActiveLayer();
        assert(pasted != nullptr);

        // ox = (200 - 400)/2 = -100, oy = (200 - 400)/2 = -100
        // (10, 10) na imagem -> (-100 + 10, -100 + 10) = (-90, -90) no canvas (coordenadas negativas!)
        Color32 px_neg = pasted->Grid().GetPixel(-90, -90);
        assert(px_neg.a == 255);
        assert(px_neg.r == 255 && px_neg.g == 0 && px_neg.b == 0);

        // (390, 390) na imagem -> (-100 + 390, -100 + 390) = (290, 290) no canvas (> largura/altura do canvas 200)
        Color32 px_pos = pasted->Grid().GetPixel(290, 290);
        assert(px_pos.a == 255);
        assert(px_pos.r == 0 && px_pos.g == 255 && px_pos.b == 0);

        std::cout << "[Teste 5] Preservação de pixels fora dos limites do canvas: SUCESSO!" << std::endl;
    }

    // Teste 6: Colar Sempre no Topo Absoluto das Camadas
    {
        Canvas canvas(400, 400);
        canvas.AddLayer("Camada 2", LayerType::Raster);
        canvas.AddLayer("Camada 3", LayerType::Raster);
        assert(canvas.LayerCount() == 3);

        // Seleciona a camada inferior (índice 0)
        canvas.SetActiveLayerIndex(0);
        assert(canvas.ActiveLayerIndex() == 0);

        // Ao colar uma imagem, ela DEVE ir para o topo absoluto (índice 3, total 4)
        QImage img(50, 50, QImage::Format_ARGB32);
        img.fill(qRgba(100, 150, 200, 255));
        auto* mime = new QMimeData();
        mime->setImageData(img);
        QGuiApplication::clipboard()->setMimeData(mime);
        LayerClipboard::Clear();

        bool paste_ok = LayerClipboard::Paste(canvas, nullptr);
        assert(paste_ok);
        assert(canvas.LayerCount() == 4);
        assert(canvas.ActiveLayerIndex() == 3);
        assert(canvas.ActiveLayer()->Name() == "Imagem Colada");

        std::cout << "[Teste 6] Inserção de camada colada sempre no topo absoluto: SUCESSO!" << std::endl;
    }

    // Teste 7: TransformTool::BeginPastedLayer com Redimensionamento Proporcional Inicial (85% do Canvas)
    {
        Canvas canvas(1000, 1000);
        // Cria camada com imagem gigante de 2000x2000
        auto big_layer = std::make_shared<Layer>("Referência Gigante", LayerType::Raster);
        big_layer->SetId(canvas.NextLayerId());
        // Preenche 4 cantos de 0 a 2000
        big_layer->Grid().SetPixel(0, 0, Color32(255, 0, 0, 255));
        big_layer->Grid().SetPixel(1999, 1999, Color32(0, 255, 0, 255));

        canvas.InsertLayer(canvas.LayerCount(), big_layer);
        int layer_id = big_layer->Id();

        TransformTool tool;
        tool.BeginPastedLayer(canvas, layer_id);
        assert(tool.IsActive());
        assert(tool.IsPastedLayer());
        assert(tool.PastedLayerId() == layer_id);

        QRectF bbox = tool.GetBoundingBox();
        // O bounding box inicial deve ter sido reduzido proporcionalmente para caber em 85% do canvas (850 px)
        assert(bbox.width() <= 850.0 + 1e-3);
        assert(bbox.height() <= 850.0 + 1e-3);
        // Deve estar centralizado no canvas (1000x1000): centro em (500, 500)
        assert(std::abs(bbox.center().x() - 500.0) < 1.0);
        assert(std::abs(bbox.center().y() - 500.0) < 1.0);

        std::cout << "[Teste 7] Redimensionamento proporcional inicial para 85% do canvas: SUCESSO!" << std::endl;
    }

    // Teste 8: Cancelamento de Transformação de Camada Colada (Remove Camada e Restaura Canvas)
    {
        Canvas canvas(500, 500);
        assert(canvas.LayerCount() == 1);

        auto temp_layer = std::make_shared<Layer>("Pasted", LayerType::Raster);
        temp_layer->SetId(canvas.NextLayerId());
        temp_layer->Grid().SetPixel(50, 50, Color32(255, 255, 0, 255));
        canvas.InsertLayer(canvas.LayerCount(), temp_layer);
        assert(canvas.LayerCount() == 2);

        TransformTool tool;
        tool.BeginPastedLayer(canvas, temp_layer->Id());
        assert(tool.IsActive());

        // Cancelar a transformação deve remover a camada colada do canvas
        tool.Cancel(canvas);
        assert(!tool.IsActive());
        assert(canvas.LayerCount() == 1);
        assert(canvas.FindLayerById(temp_layer->Id()) == nullptr);

        std::cout << "[Teste 8] Cancelamento de camada colada remove a camada: SUCESSO!" << std::endl;
    }

    // Teste 9: Confirmação de Camada Colada e Desfazer Atômico em 1 Único Passo
    {
        Canvas canvas(600, 600);
        Layer* base_layer = canvas.ActiveLayer();
        base_layer->Grid().SetPixel(10, 10, Color32(40, 50, 60, 255));
        assert(canvas.LayerCount() == 1);

        HistoryManager history;

        // Simula colagem:
        auto pasted = std::make_shared<Layer>("Ref Colada", LayerType::Raster);
        pasted->SetId(canvas.NextLayerId());
        pasted->Grid().SetPixel(50, 50, Color32(200, 100, 50, 255));
        size_t insert_idx = canvas.LayerCount();
        canvas.InsertLayer(insert_idx, pasted);
        assert(canvas.LayerCount() == 2);

        // Inicia TransformTool
        TransformTool tool;
        tool.BeginPastedLayer(canvas, pasted->Id());

        // Move a imagem colada
        tool.MouseMove(Vec2(100, 100), false);

        // Confirma transformação
        tool.Confirm(canvas);
        tool.ResetPastedState();

        // Registra AddLayer no histórico como a única ação de inserção
        history.RecordAddLayer(insert_idx, pasted);

        assert(history.CanUndo());
        assert(canvas.LayerCount() == 2);

        // Desfazer (Ctrl+Z): em 1 único passo deve remover a camada e restaurar a folha
        bool undo_ok = history.Undo(canvas);
        assert(undo_ok);
        assert(canvas.LayerCount() == 1);
        assert(canvas.FindLayerById(pasted->Id()) == nullptr);
        assert(canvas.ActiveLayer()->Grid().GetPixel(10, 10) == Color32(40, 50, 60, 255));

        // Refazer (Ctrl+Y): deve recriar a camada
        bool redo_ok = history.Redo(canvas);
        assert(redo_ok);
        assert(canvas.LayerCount() == 2);

        std::cout << "[Teste 9] Histórico atômico e Desfazer em 1 passo: SUCESSO!" << std::endl;
    }

    // Teste 10: Movimentações Repetidas da Imagem Mantêm o Tamanho Exato da Imagem Sem Distorção nem Inchaço
    {
        Canvas canvas(1000, 1000);
        auto layer = std::make_shared<Layer>("Icone", LayerType::Raster);
        layer->SetId(canvas.NextLayerId());
        // Cria imagem 100x80 na posição (200, 200)
        for (int y = 200; y < 280; ++y) {
            for (int x = 200; x < 300; ++x) {
                layer->Grid().SetPixel(x, y, Color32(255, 100, 50, 255));
            }
        }
        canvas.InsertLayer(canvas.LayerCount(), layer);

        // Transformação 1: Inicia e verifica dimensões exatas 100x80
        TransformTool tool;
        tool.Begin(canvas);
        QRectF b1 = tool.GetBoundingBox();
        assert(std::abs(b1.width() - 100.0) < 1.0);
        assert(std::abs(b1.height() - 80.0) < 1.0);
        assert(std::abs(b1.left() - 200.0) < 1.0);
        assert(std::abs(b1.top() - 200.0) < 1.0);

        // Inicia arrasto de movimentação
        tool.MousePress(Vec2(250, 240));
        tool.MouseMove(Vec2(450, 440), false); // desloca 200 px
        tool.MouseRelease();
        tool.Confirm(canvas);

        // Transformação 2: Inicia novamente sobre a imagem movida
        tool.Begin(canvas);
        QRectF b2 = tool.GetBoundingBox();
        // O bounding box DEVE permanecer estritamente 100x80 na nova posição (400, 400)!
        assert(std::abs(b2.width() - 100.0) < 1.0);
        assert(std::abs(b2.height() - 80.0) < 1.0);
        assert(std::abs(b2.left() - 400.0) < 1.0);
        assert(std::abs(b2.top() - 400.0) < 1.0);

        // Move parcialmente para fora do canvas (desloca -450 em x -> x = -50)
        tool.MousePress(Vec2(450, 440));
        tool.MouseMove(Vec2(0, 440), false);
        tool.MouseRelease();
        tool.Confirm(canvas);

        // Transformação 3: Inicia novamente com a imagem parcialmente fora do canvas
        tool.Begin(canvas);
        QRectF b3 = tool.GetBoundingBox();
        // O tamanho ainda deve ser estritamente 100x80! Sem inchaço e sem perder os pixels externos!
        assert(std::abs(b3.width() - 100.0) < 1.0);
        assert(std::abs(b3.height() - 80.0) < 1.0);
        assert(std::abs(b3.left() - (-50.0)) < 1.0);
        assert(std::abs(b3.top() - 400.0) < 1.0);
        tool.Confirm(canvas);

        std::cout << "[Teste 10] Bounding box exato sem inchaço nem distorção em múltiplas movimentações: SUCESSO!" << std::endl;
    }

    // Teste 11: Recortar respeita a trava e, pintando na máscara, mexe nela (não no desenho)
    {
        const Color32 ink(40, 50, 60, 255);
        const RectI area(0, 0, 32, 32);
        auto canvas = std::make_shared<Canvas>(64, 64, 300.0);
        canvas->AddLayer("Tinta", LayerType::Raster);
        for (int i = 0; i < 64 * 64; ++i) {
            canvas->ActiveLayer()->Grid().SetPixel(i % 64, i / 64, ink);
        }
        BrushEngine engine;
        Renderer renderer{1};
        CanvasWidget widget(canvas, engine, renderer);
        Layer* layer = canvas->ActiveLayer();
        canvas->GetSelection().SelectRect(area);
        widget.Cut();
        assert(layer->Grid().GetPixel(5, 5).a == 0 && layer->Grid().GetPixel(40, 40) == ink);
        assert(widget.History().Undo(*canvas));
        assert(layer->Grid().GetPixel(5, 5) == ink);

        layer->SetLocked(true);
        widget.Cut();
        assert(layer->Grid().GetPixel(5, 5) == ink);
        canvas->GetSelection().Clear();
        widget.Cut();
        assert(canvas->LayerCount() == 2 && canvas->ActiveLayer() == layer);
        layer->SetLocked(false);

        layer->EnableMask();
        layer->SetMaskPaintTarget(true);
        const Color32 hidden(0, 0, 0, 255);
        for (int i = 0; i < 64 * 64; ++i) {
            layer->MaskGrid().SetPixel(i % 64, i / 64, hidden);
        }
        canvas->GetSelection().SelectRect(area);
        widget.Cut();
        assert(layer->Grid().GetPixel(5, 5) == ink);
        assert(layer->MaskGrid().GetPixel(5, 5).a == 0 && layer->MaskGrid().GetPixel(40, 40) == hidden);
        layer->SetMaskPaintTarget(false);

        canvas->GetSelection().Clear();
        widget.Cut();   // sem seleção e sem trava, a camada sai
        assert(canvas->LayerCount() == 1);
        assert(widget.History().Undo(*canvas) && canvas->LayerCount() == 2);
        std::cout << "[Teste 11] Recortar com trava e com mascara: SUCESSO!" << std::endl;
    }

    std::cout << "==============================================" << std::endl;
    std::cout << " TODOS OS TESTES DE CLIPBOARD PASSARAM (11/11)!" << std::endl;
    std::cout << "==============================================" << std::endl;
    return 0;
}
