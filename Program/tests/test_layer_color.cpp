#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/qt_bridge/renderer_qt_adapter.hpp"
#include "../src/io/draw_io.hpp"
#include <iostream>
#include <cassert>
#include <filesystem>

using namespace Draw;
namespace fs = std::filesystem;

int main(int, char**) {
    std::cout << "=== DRAW Studio: Suíte de Testes para Efeito Cor da Camada (CSP) ===" << std::endl;

    // 1. Teste de matemática do ApplyLayerColor
    {
        std::cout << "[Teste 1] Validando matemática de interpolação duotone..." << std::endl;
        Color32 layer_color(43, 130, 232, 255); // Azul CSP (#2B82E8)
        Color32 sub_color(255, 255, 255, 255);  // Branco

        // Preto puro -> deve mapear 100% para layer_color
        Color32 black(0, 0, 0, 255);
        Color32 mapped_black = ApplyLayerColor(black, layer_color, sub_color);
        assert(mapped_black.r == layer_color.r);
        assert(mapped_black.g == layer_color.g);
        assert(mapped_black.b == layer_color.b);
        assert(mapped_black.a == 255);

        // Branco puro -> deve mapear 100% para sub_color
        Color32 white(255, 255, 255, 255);
        Color32 mapped_white = ApplyLayerColor(white, layer_color, sub_color);
        assert(mapped_white.r == sub_color.r);
        assert(mapped_white.g == sub_color.g);
        assert(mapped_white.b == sub_color.b);
        assert(mapped_white.a == 255);

        // Transparência parcial deve ser estritamente preservada
        Color32 semi_black(0, 0, 0, 127);
        Color32 mapped_semi = ApplyLayerColor(semi_black, layer_color, sub_color);
        assert(mapped_semi.a == 127);
        assert(mapped_semi.r == layer_color.r);

        std::cout << " -> SUCESSO: Interpolação duotone correta!" << std::endl;
    }

    // 2. Teste de propriedades da camada e Clone()
    {
        std::cout << "[Teste 2] Validando atributos de camada e Clone()..." << std::endl;
        Layer layer("Teste");
        assert(!layer.HasLayerColor());

        Color32 blue(43, 130, 232, 255);
        Color32 red(255, 0, 0, 255);
        layer.SetLayerColorEnabled(true);
        layer.SetLayerColor(blue);
        layer.SetSubColor(red);

        assert(layer.HasLayerColor());
        assert(layer.LayerColor() == blue);
        assert(layer.SubColor() == red);

        auto clone = layer.Clone();
        assert(clone->HasLayerColor());
        assert(clone->LayerColor() == blue);
        assert(clone->SubColor() == red);

        std::cout << " -> SUCESSO: Propriedades e Clone() verificados!" << std::endl;
    }

    // 3. Teste de Undo / Redo no HistoryManager
    {
        std::cout << "[Teste 3] Validando Undo e Redo no HistoryManager..." << std::endl;
        Canvas canvas(64, 64);
        HistoryManager history;

        auto layer = canvas.ActiveLayer();
        assert(layer != nullptr);
        assert(!layer->HasLayerColor());

        // Habilita efeito e grava histórico
        history.RecordLayerColorEnabled(layer->Id(), false, true);
        layer->SetLayerColorEnabled(true);
        assert(layer->HasLayerColor());

        // Undo -> deve desabilitar
        history.Undo(canvas);
        assert(!layer->HasLayerColor());

        // Redo -> deve habilitar
        history.Redo(canvas);
        assert(layer->HasLayerColor());

        // Altera cor e grava histórico
        Color32 original_color = layer->LayerColor();
        Color32 original_sub = layer->SubColor();
        Color32 new_color(10, 20, 30, 255);
        Color32 new_sub(200, 150, 100, 255);
        history.RecordLayerColor(layer->Id(), original_color, new_color, original_sub, new_sub);
        layer->SetLayerColor(new_color);
        layer->SetSubColor(new_sub);
        assert(layer->LayerColor() == new_color);
        assert(layer->SubColor() == new_sub);

        // Undo -> restaura cores originais
        history.Undo(canvas);
        assert(layer->LayerColor() == original_color);
        assert(layer->SubColor() == original_sub);

        // Redo -> restaura novas cores
        history.Redo(canvas);
        assert(layer->LayerColor() == new_color);
        assert(layer->SubColor() == new_sub);

        std::cout << " -> SUCESSO: Undo/Redo operando com perfeição!" << std::endl;
    }

    // 4. Teste de renderização / composição
    {
        std::cout << "[Teste 4] Validando renderização com ApplyLayerColor..." << std::endl;
        Canvas canvas(64, 64);
        auto layer = canvas.ActiveLayer();
        assert(layer != nullptr);
        // Pinta pixel preto na coordenada (10, 10)
        layer->Grid().SetPixel(10, 10, Color32(0, 0, 0, 255));

        // Sem efeito (fundo branco do canvas, pixel preto na camada)
        Renderer renderer;
        QImage target(64, 64, QImage::Format_ARGB32_Premultiplied);
        target.fill(Qt::transparent);
        CompositeRect(renderer, canvas, target, RectI(0, 0, 64, 64));
        QRgb rendered_pixel = target.pixel(10, 10);
        assert(qRed(rendered_pixel) == 0 && qGreen(rendered_pixel) == 0 && qBlue(rendered_pixel) == 0);

        // Com efeito ativado (azul CSP)
        Color32 blue(43, 130, 232, 255);
        layer->SetLayerColorEnabled(true);
        layer->SetLayerColor(blue);
        layer->SetSubColor(Color32(255, 255, 255, 255));

        CompositeRect(renderer, canvas, target, RectI(0, 0, 64, 64));
        QRgb rendered_with_effect = target.pixel(10, 10);
        assert(qRed(rendered_with_effect) == blue.r);
        assert(qGreen(rendered_with_effect) == blue.g);
        assert(qBlue(rendered_with_effect) == blue.b);

        std::cout << " -> SUCESSO: CompositeRect composita corretamente com Layer Color!" << std::endl;
    }


    // 5. Teste de Serialização / Deserialização (.draw)
    {
        std::cout << "[Teste 5] Validando salvamento e carregamento no formato .draw..." << std::endl;
        // Fora da arvore de codigo e sem depender de pasta criada por outro teste (o caminho
        // relativo antigo so existia porque o GoldenReplay a criava dentro de build/).
        const std::string temp_file =
            (fs::temp_directory_path() / "draw_test_layer_color.draw").string();

        Color32 blue(43, 130, 232, 255);
        Color32 orange(255, 128, 0, 255);

        {
            Canvas canvas(64, 64);
            auto layer = canvas.ActiveLayer();
            assert(layer != nullptr);
            layer->SetLayerColorEnabled(true);
            layer->SetLayerColor(blue);
            layer->SetSubColor(orange);
            layer->Grid().SetPixel(5, 5, Color32(0, 0, 0, 255));

            auto status = DrawIO::Save(temp_file, canvas);
            assert(IsOk(status));
        }

        {
            Canvas loaded_canvas(1, 1);
            auto status = DrawIO::Load(temp_file, loaded_canvas);
            assert(IsOk(status));
            assert(loaded_canvas.LayerCount() >= 1);

            auto loaded_layer = loaded_canvas.ActiveLayer();
            assert(loaded_layer != nullptr);
            assert(loaded_layer->HasLayerColor());
            assert(loaded_layer->LayerColor() == blue);
            assert(loaded_layer->SubColor() == orange);
        }

        fs::remove(temp_file);
        std::cout << " -> SUCESSO: Serialização e deserialização .draw 100% íntegra!" << std::endl;
    }

    std::cout << "\n=============================================" << std::endl;
    std::cout << " TODOS OS TESTES DE COR DA CAMADA PASSARAM!" << std::endl;
    std::cout << "=============================================" << std::endl;
    return 0;
}
