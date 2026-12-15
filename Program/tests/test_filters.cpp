#include "../src/filters/filter_math.hpp"
#include "../src/filters/filter_runner.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/history/history_manager.hpp"
#include <iostream>
#include <cassert>
#include <cmath>

using namespace Draw;

void TestBrightnessContrastMath() {
    std::cout << "[Teste 1] Validando matemática de Brilho e Contraste..." << std::endl;

    std::array<uint8_t, 256> lut_identity;
    FilterMath::BuildBrightnessContrastLut(0, 0, lut_identity);
    for (int i = 0; i < 256; ++i) {
        assert(lut_identity[static_cast<size_t>(i)] == static_cast<uint8_t>(i));
    }

    // Brilho positivo eleva valores
    std::array<uint8_t, 256> lut_bright;
    FilterMath::BuildBrightnessContrastLut(20, 0, lut_bright);
    assert(lut_bright[100] > 100);
    assert(lut_bright[0] > 0);
    assert(lut_bright[255] == 255); // clamped

    // Contraste positivo estende extremos em torno de 128
    std::array<uint8_t, 256> lut_contrast;
    FilterMath::BuildBrightnessContrastLut(0, 50, lut_contrast);
    assert(std::abs(static_cast<int>(lut_contrast[128]) - 128) <= 1);
    assert(lut_contrast[200] > 200);
    assert(lut_contrast[50] < 50);

    // Teste de transparência preservada
    Color32 trans = Color32::Transparent();
    Color32 out_trans = FilterMath::ApplyLut(trans, lut_bright);
    assert(out_trans.a == 0);

    std::cout << " -> SUCESSO: LUT de Brilho e Contraste precisa e preserva transparência!" << std::endl;
}

void TestHueSaturationMath() {
    std::cout << "[Teste 2] Validando conversão e rotação HSV..." << std::endl;

    // Vermelho puro: H=0, S=1, V=1
    float h = 0, s = 0, v = 0;
    Color32 red(255, 0, 0, 255);
    FilterMath::RgbToHsv(red, h, s, v);
    assert(std::abs(h - 0.0f) < 1e-3f);
    assert(std::abs(s - 1.0f) < 1e-3f);
    assert(std::abs(v - 1.0f) < 1e-3f);

    Color32 back_red = FilterMath::HsvToRgb(h, s, v, 255);
    assert(back_red.r == 255 && back_red.g == 0 && back_red.b == 0);

    // Rotação de matiz: Vermelho + 120° = Verde puro
    Color32 green_rot = FilterMath::ApplyHsvAdjustment(red, 120, 0, 0);
    assert(green_rot.g > 250 && green_rot.r < 5 && green_rot.b < 5);

    // Rotação de matiz: Vermelho + 240° = Azul puro
    Color32 blue_rot = FilterMath::ApplyHsvAdjustment(red, 240, 0, 0);
    assert(blue_rot.b > 250 && blue_rot.r < 5 && blue_rot.g < 5);

    // Saturação -100%: vira escala de cinza puro
    Color32 gray = FilterMath::ApplyHsvAdjustment(red, 0, -100, 0);
    assert(gray.r == gray.g && gray.g == gray.b);

    std::cout << " -> SUCESSO: HSV redondo e rotação angular sem perda!" << std::endl;
}

void TestGaussianBlurMath() {
    std::cout << "[Teste 3] Validando Convolução Gaussiana..." << std::endl;

    std::vector<float> kernel;
    FilterMath::ComputeGaussianKernel(5.0f, kernel);
    assert(!kernel.empty());

    float sum = 0.0f;
    for (float w : kernel) sum += w;
    assert(std::abs(sum - 1.0f) < 1e-4f);

    // Imagem 16x16 com bloco branco central
    constexpr int32_t w = 16, h = 16;
    std::vector<Color32> src(w * h, Color32::Transparent());
    std::vector<Color32> dst(w * h, Color32::Transparent());

    for (int y = 6; y < 10; ++y) {
        for (int x = 6; x < 10; ++x) {
            src[static_cast<size_t>(y * w + x)] = Color32(200, 100, 50, 255);
        }
    }

    FilterMath::SeparableGaussianBlur(src.data(), dst.data(), w, h, 2.0f);

    // O centro deve manter cor desfeita, e os vizinhos externos devem receber alfa > 0
    Color32 center = dst[7 * w + 7];
    assert(center.a > 0);
    assert(center.r > 150);

    Color32 outside = dst[4 * w + 7];
    assert(outside.a > 0 && outside.a < 255);
    // Não pode criar aberração cromática escura
    assert(outside.r > outside.g && outside.g > outside.b);

    std::cout << " -> SUCESSO: Desfoque gaussiano suave, conservativo e sem borda preta!" << std::endl;
}

void TestFilterRunnerAndUndoRedo() {
    std::cout << "[Teste 4] Validando FilterRunner, Seleção e Undo/Redo..." << std::endl;

    Canvas canvas(256, 256);
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);

    // Preenche retângulo vermelho (50, 50) a (150, 150)
    Color32 red(255, 0, 0, 255);
    for (int y = 50; y < 150; ++y) {
        for (int x = 50; x < 150; ++x) {
            layer->Grid().SetPixel(x, y, red);
        }
    }

    std::unordered_map<uint64_t, TilePtr> base_tiles;
    FilterRunner::CaptureLayerTiles(canvas, *layer, base_tiles);
    assert(!base_tiles.empty());

    HistoryManager history;
    DocumentTransaction tx(canvas, history, "Teste Filtro");
    tx.CaptureOldTiles(layer->Id(), base_tiles);

    // 1. Aplica filtro de Matiz (+120° = Verde)
    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::ApplyHueSaturation(canvas, *layer, 120, 0, 0, base_tiles, dirty);

    Color32 pixel_after = layer->Grid().GetPixel(100, 100);
    assert(pixel_after.g > 250 && pixel_after.r < 5);

    tx.Commit();
    assert(history.CanUndo());

    // 2. Undo: deve restaurar exatamente o vermelho original
    history.Undo(canvas);
    Color32 pixel_restored = layer->Grid().GetPixel(100, 100);
    assert(pixel_restored.r == 255 && pixel_restored.g == 0);

    // 3. Redo: deve reaplicar o verde
    history.Redo(canvas);
    Color32 pixel_redone = layer->Grid().GetPixel(100, 100);
    assert(pixel_redone.g > 250 && pixel_redone.r < 5);

    std::cout << " -> SUCESSO: FilterRunner integrado a transações, Undo e Redo!" << std::endl;
}

void TestFilterWithSelectionMask() {
    std::cout << "[Teste 5] Validando respeito estrito à máscara de seleção..." << std::endl;

    Canvas canvas(256, 256);
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);

    // Preenche quadrado vermelho de 0 a 100
    Color32 red(255, 0, 0, 255);
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 100; ++x) {
            layer->Grid().SetPixel(x, y, red);
        }
    }

    // Seleciona apenas a metade direita [50, 0, 100, 100]
    canvas.GetSelection().SelectRect(RectI(50, 0, 100, 100));

    std::unordered_map<uint64_t, TilePtr> base_tiles;
    FilterRunner::CaptureLayerTiles(canvas, *layer, base_tiles);

    // Aplica Brilho -100 (escurece para preto)
    std::vector<std::pair<int32_t, int32_t>> dirty;
    FilterRunner::ApplyBrightnessContrast(canvas, *layer, -100, 0, base_tiles, dirty);

    // Pixel fora da seleção (25, 50) DEVE permanecer vermelho intacto
    Color32 unselected_pix = layer->Grid().GetPixel(25, 50);
    assert(unselected_pix.r == 255 && unselected_pix.g == 0 && unselected_pix.b == 0);

    // Pixel dentro da seleção (75, 50) DEVE estar escurecido (preto)
    Color32 selected_pix = layer->Grid().GetPixel(75, 50);
    assert(selected_pix.r == 0 && selected_pix.g == 0 && selected_pix.b == 0);

    std::cout << " -> SUCESSO: Região fora da seleção protegida com 100% de precisão!" << std::endl;
}

int main(int, char**) {
    std::cout << "=== DRAW Studio: Suíte de Testes de Filtros de Imagem ===" << std::endl;
    TestBrightnessContrastMath();
    TestHueSaturationMath();
    TestGaussianBlurMath();
    TestFilterRunnerAndUndoRedo();
    TestFilterWithSelectionMask();
    std::cout << "TODOS OS TESTES DE FILTROS PASSARAM COM SUCESSO!" << std::endl;
    return 0;
}
