#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/render/tile_pixel_convert.hpp"

#include <QApplication>
#include <QImage>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

TileSurface SurfaceFromImage(QImage& img) {
    return TileSurface{
        img.bits(),
        static_cast<int32_t>(img.bytesPerLine()),
        img.width(),
        img.height(),
        false
    };
}

void FillRect(Layer& layer, int x0, int y0, int x1, int y1, Color32 color) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

void TestProjectionCacheHitsAndInvalidation() {
    std::cout << "[Teste 1] Testando TileProjectionCache (hits, misses e invalidacao de base)..." << std::endl;
    Canvas canvas(256, 256, 300.0);
    canvas.ClearLayers();

    LayerPtr base = canvas.AddLayer("Base", LayerType::Raster);
    LayerPtr mid = canvas.AddLayer("Mid", LayerType::Raster);
    LayerPtr top = canvas.AddLayer("Top", LayerType::Raster);
    FillRect(*base, 0, 0, 128, 128, Color32(255, 0, 0, 255));
    FillRect(*mid, 10, 10, 80, 80, Color32(0, 255, 0, 180));
    FillRect(*top, 30, 30, 60, 60, Color32(0, 0, 255, 200));
    canvas.SetActiveLayerIndex(2);

    Renderer renderer(1);
    renderer.ResetCacheStats();

    QImage out_img(Tile::SIZE, Tile::SIZE, QImage::Format_RGBA8888);
    out_img.fill(Qt::transparent);
    TileSurface surface = SurfaceFromImage(out_img);

    assert(renderer.CompositeTile(canvas, 0, 0, surface));
    const auto s1 = renderer.TotalCacheStats();
    assert(s1.misses >= 1);
    assert(s1.stores >= 1);

    // Segunda composicao sem alteracao nas camadas inferiores deve acertar o cache
    out_img.fill(Qt::transparent);
    assert(renderer.CompositeTile(canvas, 0, 0, surface));
    const auto s2 = renderer.TotalCacheStats();
    assert(s2.hits > s1.hits);

    // Alterar apenas a camada ativa superior mantém a projeção base válida (novo cache hit)
    top->Grid().SetPixel(35, 35, Color32(255, 255, 0, 255));
    assert(renderer.CompositeTile(canvas, 0, 0, surface));
    const auto s3 = renderer.TotalCacheStats();
    assert(s3.hits > s2.hits);

    // Editar camada inferior (mid) muda a revisão da pilha base => cache miss + novo store
    mid->Grid().SetPixel(15, 15, Color32(255, 255, 255, 255));
    assert(renderer.CompositeTile(canvas, 0, 0, surface));
    const auto s4 = renderer.TotalCacheStats();
    assert(s4.misses > s3.misses);
    assert(s4.stores > s3.stores);

    // Reordenar camadas inferiores + invalidar cache altera a composição
    canvas.MoveLayer(1, 0);
    canvas.SetActiveLayerIndex(2);
    renderer.InvalidateProjectionCaches();
    assert(renderer.CompositeTile(canvas, 0, 0, surface));
    const auto s5 = renderer.TotalCacheStats();
    assert(s5.misses > s4.misses);
}

void TestClippingMasksAndFolders() {
    std::cout << "[Teste 2] Testando Clipping Group, Mascara de Camada e Pasta (opacidade/visibilidade)..." << std::endl;
    Canvas canvas(256, 256, 300.0);
    canvas.ClearLayers();

    LayerPtr folder = canvas.AddFolder("Pasta Grupo");
    folder->SetOpacity(0.5f);

    LayerPtr base = canvas.AddLayer("Base Mascara", LayerType::Raster);
    base->SetParentFolderId(folder->Id());
    FillRect(*base, 20, 20, 60, 60, Color32(200, 50, 50, 255));
    // F25: a máscara guarda quanto esconde. Metade de cima escondida (255); a de baixo fica sem
    // nada pintado, que é o mesmo que tudo à mostra.
    base->EnableMask(true);
    for (int y = 20; y < 40; ++y) {
        for (int x = 20; x < 60; ++x) {
            base->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, 255));
        }
    }

    LayerPtr clip = canvas.AddLayer("Corte", LayerType::Raster);
    clip->SetParentFolderId(folder->Id());
    clip->SetClippingGroup(true);
    FillRect(*clip, 10, 40, 80, 70, Color32(20, 80, 220, 255));

    Renderer renderer(1);
    QImage img(Tile::SIZE, Tile::SIZE, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    TileSurface surface = SurfaceFromImage(img);
    assert(renderer.CompositeTile(canvas, 0, 0, surface));

    // Região que a máscara esconde por inteiro deve ficar transparente
    assert(qAlpha(img.pixel(30, 30)) == 0);
    // Fora do traço base, camada de clipping não pode vazar
    assert(qAlpha(img.pixel(15, 50)) == 0);
    // Dentro do traço base + máscara visível + pasta 0.5f -> alfa > 0 e azul visível
    const QRgb inside = img.pixel(40, 50);
    assert(qAlpha(inside) > 0 && qAlpha(inside) < 255);
    assert(qBlue(inside) > qRed(inside));

    // Ocultar a pasta oculta todos os filhos
    folder->SetVisible(false);
    img.fill(Qt::transparent);
    assert(!renderer.CompositeTile(canvas, 0, 0, surface));
    assert(qAlpha(img.pixel(40, 50)) == 0);
}

void TestOutOfBoundsAndWorkerDeterminism() {
    std::cout << "[Teste 3] Testando ClearTileOutOfBounds e bit-exatidao multi-worker..." << std::endl;
    Canvas canvas(300, 200, 300.0);
    canvas.ClearLayers();

    LayerPtr base = canvas.AddLayer("Base", LayerType::Raster);
    FillRect(*base, 0, 0, 300, 200, Color32(180, 90, 40, 220));
    LayerPtr over = canvas.AddLayer("Overlay", LayerType::Raster);
    over->SetBlendMode(BlendMode::Multiply);
    over->SetOpacity(0.6f);
    FillRect(*over, 50, 20, 290, 190, Color32(90, 180, 230, 255));

    QImage oob_img(Tile::SIZE, Tile::SIZE, QImage::Format_RGBA8888);
    oob_img.fill(qRgba(255, 255, 255, 255));
    TileSurface oob_surface = SurfaceFromImage(oob_img);
    ClearTileOutOfBounds(canvas, oob_surface, 256, 0);
    assert(qAlpha(oob_img.pixel(10, 10)) == 255);
    assert(qAlpha(oob_img.pixel(44, 10)) == 0);
    assert(qAlpha(oob_img.pixel(10, 200)) == 0);

    Renderer single(1);
    Renderer multi(4);
    const std::vector<std::pair<int32_t, int32_t>> tiles = {{0, 0}, {1, 0}};

    std::vector<QImage> imgs_single(2, QImage(Tile::SIZE, Tile::SIZE, QImage::Format_RGBA8888));
    std::vector<QImage> imgs_multi(2, QImage(Tile::SIZE, Tile::SIZE, QImage::Format_RGBA8888));
    std::vector<TileSurface> surf_single;
    std::vector<TileSurface> surf_multi;
    for (size_t i = 0; i < 2; ++i) {
        imgs_single[i].fill(Qt::transparent);
        imgs_multi[i].fill(Qt::transparent);
        surf_single.push_back(SurfaceFromImage(imgs_single[i]));
        surf_multi.push_back(SurfaceFromImage(imgs_multi[i]));
    }

    const auto res_single = single.CompositeTilesInto(canvas, tiles, surf_single);
    const auto res_multi = multi.CompositeTilesInto(canvas, tiles, surf_multi);
    assert(res_single == res_multi);

    for (size_t i = 0; i < 2; ++i) {
        const size_t bytes = static_cast<size_t>(imgs_single[i].sizeInBytes());
        assert(std::memcmp(imgs_single[i].constBits(), imgs_multi[i].constBits(), bytes) == 0);
    }
}

// A conversão para a tela em SSE2 dá os mesmos bytes da referência: todo par canal × alfa, em
// linhas de vários comprimentos (o resto que não fecha 4 pixels cai na referência).
void TestPremultiplyRowMatchesReference() {
    std::cout << "[Teste 4] Conversao para ARGB32 pre-multiplicado: SSE2 igual a referencia..." << std::endl;
    constexpr int kLevels = 256;
    constexpr int kMaxTail = 9;        // comprimentos de 256 a 265: todos os restos de 4, duas vezes
    constexpr int kBlueStep = 7;       // azul diferente do vermelho e do verde em cada pixel
    constexpr uint32_t kUntouched = 0xDEADBEEFu;

    std::vector<Color32> row(static_cast<size_t>(kLevels + kMaxTail));
    std::vector<uint32_t> expected(row.size() + 1);
    std::vector<uint32_t> actual(row.size() + 1);
    for (int alpha = 0; alpha < kLevels; ++alpha) {
        for (size_t i = 0; i < row.size(); ++i) {
            const int channel = static_cast<int>(i) % kLevels;
            row[i] = Color32(static_cast<uint8_t>(channel), static_cast<uint8_t>(kLevels - 1 - channel),
                             static_cast<uint8_t>((channel * kBlueStep + alpha) % kLevels),
                             static_cast<uint8_t>(alpha));
        }
        for (int tail = 0; tail <= kMaxTail; ++tail) {
            const int32_t width = kLevels + tail;
            std::fill(expected.begin(), expected.end(), kUntouched);
            std::fill(actual.begin(), actual.end(), kUntouched);
            ConvertRowToPremultipliedARGB32Reference(row.data(), expected.data(), width);
            ConvertRowToPremultipliedARGB32(row.data(), actual.data(), width);
            assert(expected == actual);                                   // mesmos bytes, pixel a pixel
            assert(actual[static_cast<size_t>(width)] == kUntouched);     // nada gravado além da linha
        }
    }
    // Linhas curtas (menos de 4 pixels) e vazia.
    for (int32_t width = 0; width < 4; ++width) {
        std::fill(expected.begin(), expected.end(), kUntouched);
        std::fill(actual.begin(), actual.end(), kUntouched);
        ConvertRowToPremultipliedARGB32Reference(row.data(), expected.data(), width);
        ConvertRowToPremultipliedARGB32(row.data(), actual.data(), width);
        assert(expected == actual);
    }
    std::cout << " -> SUCESSO: 256 alfas x 256 canais, bytes identicos!" << std::endl;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    TestProjectionCacheHitsAndInvalidation();
    TestClippingMasksAndFolders();
    TestOutOfBoundsAndWorkerDeterminism();
    TestPremultiplyRowMatchesReference();

    std::cout << "Todos os testes de CompositorLayers passaram com sucesso!" << std::endl;
    return 0;
}
