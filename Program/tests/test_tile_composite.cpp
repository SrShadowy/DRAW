#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/qt_bridge/renderer_qt_adapter.hpp"
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <thread>
#include <vector>
#include <cassert>

using namespace Draw;

int main(int, char**) {
    std::cout << "=== DRAW Studio: Teste de Ladrilhos, Clipping e Cache de Projeção ===" << std::endl;

    // Teste 1: Limpeza transparente de bordas excedentes em ladrilhos parciais
    {
        std::cout << "[Teste 1] Validando padding transparente em ladrilhos na borda do canvas..." << std::endl;
        Canvas canvas(1920, 1080, 300.0);
        Layer* layer = canvas.ActiveLayer();
        assert(layer != nullptr);

        // Pinta todo o ladrilho (7, 4) com azul na camada
        // tx=7 vai de 1792 a 2048 (canvas termina em 1920, 128px válidos)
        // ty=4 vai de 1024 a 1280 (canvas termina em 1080, 56px válidos)
        Color32 blue(0, 0, 255, 255);
        for (int y = 1024; y < 1280; ++y) {
            for (int x = 1792; x < 2048; ++x) {
                layer->Grid().SetPixel(x, y, blue);
            }
        }

        Renderer renderer;
        QImage tile_img;
        bool has_content = CompositeTile(renderer, canvas, 7, 4, tile_img);
        assert(has_content);
        assert(tile_img.width() == Tile::SIZE && tile_img.height() == Tile::SIZE);

        // Pixels dentro da folha (x < 128, y < 56) devem ter conteúdo
        for (int y = 0; y < 56; ++y) {
            for (int x = 0; x < 128; ++x) {
                QRgb p = tile_img.pixel(x, y);
                assert(qAlpha(p) > 0);
            }
        }

        // Pixels FORA da folha (x >= 128 ou y >= 56) DEVEM ser 100% transparentes (alpha = 0)
        for (int y = 56; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                QRgb p = tile_img.pixel(x, y);
                assert(qAlpha(p) == 0);
            }
        }
        for (int y = 0; y < 56; ++y) {
            for (int x = 128; x < 256; ++x) {
                QRgb p = tile_img.pixel(x, y);
                assert(qAlpha(p) == 0);
            }
        }
        std::cout << " -> SUCESSO: Padding de ladrilhos de borda é estritamente transparente!" << std::endl;
    }

    // Teste 2: Invalidação do cache de projeção ao alterar camada inferior
    {
        std::cout << "[Teste 2] Validando invalidação de cache de projeção via revisão de camada..." << std::endl;
        Canvas canvas(512, 512, 300.0);
        Layer* layer1 = canvas.ActiveLayer();
        assert(layer1 != nullptr);

        // Camada 1: preenche ladrilho (0, 0) com azul
        Color32 blue(0, 0, 255, 255);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                layer1->Grid().SetPixel(x, y, blue);
            }
        }
        layer1->BumpRevision();

        // Camada 2: cria no topo com vermelho semi-transparente
        auto layer2 = std::make_shared<Layer>("Camada 2", LayerType::Raster);
        layer2->SetId(canvas.NextLayerId());
        layer2->SetOpacity(0.5f);
        Color32 red(255, 0, 0, 255);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                layer2->Grid().SetPixel(x, y, red);
            }
        }
        layer2->BumpRevision();
        canvas.InsertLayer(1, layer2);

        Renderer renderer;
        QImage comp1;
        CompositeTile(renderer, canvas, 0, 0, comp1);
        QRgb p1 = comp1.pixel(100, 100);
        // Vermelho 50% sobre azul: R > 0 e B > 0
        assert(qRed(p1) > 0 && qBlue(p1) > 0);

        // Agora altera a Camada 1 (inferior) para Verde puro SEM chamar BumpRevision()!
        // O Tile::SetPixel() incrementa tile revision_ automaticamente.
        Color32 green(0, 255, 0, 255);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                layer1->Grid().SetPixel(x, y, green);
            }
        }

        // Recompõe: o cache de projeção DEVE detectar a mudança de revisão do ladrilho da Camada 1
        QImage comp2;
        CompositeTile(renderer, canvas, 0, 0, comp2);
        QRgb p2 = comp2.pixel(100, 100);

        // Deve conter Verde e Vermelho, e ZERO Azul!
        assert(qBlue(p2) == 0);
        assert(qGreen(p2) > 0);
        assert(qRed(p2) > 0);

        std::cout << " -> SUCESSO: Cache de projeção invalida e recompõe via SetPixel() sem BumpRevision() manual!" << std::endl;
    }

    // Teste 3: Gate de Regressão da Etapa 0 — Comparação Bit-Exata Pilha Aleatória com Ativa em 0..N-1
    {
        std::cout << "[Teste 3] Gate Etapa 0: Bit-exato com camada ativa em todas as posições 0..N-1..." << std::endl;
        constexpr size_t kNumLayers = 5;
        Canvas canvas(512, 512, 300.0);
        canvas.ClearLayers();

        const BlendMode modes[kNumLayers] = {
            BlendMode::Normal, BlendMode::Multiply, BlendMode::Screen, BlendMode::Overlay, BlendMode::Normal
        };
        const float opacities[kNumLayers] = { 1.0f, 0.75f, 0.6f, 0.85f, 0.5f };

        for (size_t l = 0; l < kNumLayers; ++l) {
            auto layer = std::make_shared<Layer>("Layer " + std::to_string(l), LayerType::Raster);
            layer->SetId(canvas.NextLayerId());
            layer->SetBlendMode(modes[l]);
            layer->SetOpacity(opacities[l]);

            // Preenche o tile (0, 0) com padrão determinístico
            for (int32_t y = 0; y < 256; ++y) {
                for (int32_t x = 0; x < 256; ++x) {
                    uint8_t r = static_cast<uint8_t>((x * 17 + y * 31 + l * 53) % 256);
                    uint8_t g = static_cast<uint8_t>((x * 37 + y * 13 + l * 71) % 256);
                    uint8_t b = static_cast<uint8_t>((x * 23 + y * 41 + l * 19) % 256);
                    uint8_t a = static_cast<uint8_t>(180 + ((x + y + l * 20) % 76));
                    layer->Grid().SetPixel(x, y, Color32(r, g, b, a));
                }
            }
            canvas.InsertLayer(l, layer);
        }

        Renderer cached_renderer;

        // Testa cada camada 0..N-1 como ativa
        for (size_t active_pos = 0; active_pos < kNumLayers; ++active_pos) {
            canvas.SetActiveLayerIndex(active_pos);

            // 1. Composição com cache (quente após a primeira chamada)
            QImage cached_img;
            bool ok1 = CompositeTile(cached_renderer, canvas, 0, 0, cached_img);
            assert(ok1);

            // Executa uma segunda vez para garantir que lê do cache quente
            ok1 = CompositeTile(cached_renderer, canvas, 0, 0, cached_img);
            assert(ok1);

            // 2. Composição sem cache (novo renderer a cada vez)
            Renderer uncached_renderer;
            uncached_renderer.ProjectionCache().InvalidateAll();
            QImage uncached_img;
            bool ok2 = CompositeTile(uncached_renderer, canvas, 0, 0, uncached_img);
            assert(ok2);

            // 3. Verificação Bit-Exata: 0 pixels de diferença em 65.536 pixels
            int diff_count = 0;
            for (int y = 0; y < 256; ++y) {
                for (int x = 0; x < 256; ++x) {
                    if (cached_img.pixel(x, y) != uncached_img.pixel(x, y)) {
                        diff_count++;
                    }
                }
            }
            if (diff_count > 0) {
                std::cerr << "FALHA: Ativa em pos " << active_pos << " divergiu em " 
                          << diff_count << " pixels!" << std::endl;
            }
            assert(diff_count == 0);
        }

        // 4. Teste de mutação via SetPixel() sem BumpRevision() com camada ativa no meio (pos 2)
        canvas.SetActiveLayerIndex(2);
        Layer* bottom_layer = canvas.GetLayer(0);
        assert(bottom_layer != nullptr);

        // Altera pixels na camada da base (abaixo da ativa)
        bottom_layer->Grid().SetPixel(42, 42, Color32(255, 255, 0, 255));
        bottom_layer->Grid().SetPixel(100, 100, Color32(0, 255, 255, 255));

        QImage mutated_cached;
        bool ok_mut1 = CompositeTile(cached_renderer, canvas, 0, 0, mutated_cached);
        assert(ok_mut1);

        Renderer uncached_mut;
        QImage mutated_uncached;
        bool ok_mut2 = CompositeTile(uncached_mut, canvas, 0, 0, mutated_uncached);
        assert(ok_mut2);

        int mut_diff = 0;
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                if (mutated_cached.pixel(x, y) != mutated_uncached.pixel(x, y)) {
                    mut_diff++;
                }
            }
        }
        assert(mut_diff == 0);

        std::cout << " -> SUCESSO GATE ETAPA 0: Bit-exato (0 px de desvio) em todas as " 
                  << kNumLayers << " posições da camada ativa e após SetPixel()!" << std::endl;
    }

    // Teste 4: Composição paralela produz saída idêntica em 1..N trabalhadores
    {
        std::cout << "[Teste 4] Identidade de composicao entre 1 e N trabalhadores..." << std::endl;

        Canvas canvas(1024, 1024, 300.0);
        canvas.ClearLayers();

        constexpr size_t kLayers = 6;
        for (size_t l = 0; l < kLayers; ++l) {
            auto layer = std::make_shared<Layer>("L" + std::to_string(l), LayerType::Raster);
            layer->SetId(canvas.NextLayerId());
            layer->SetBlendMode((l % 2 == 0) ? BlendMode::Normal : BlendMode::Multiply);
            layer->SetOpacity(0.55f + 0.07f * static_cast<float>(l));
            // Preenche os 4 ladrilhos com padrao deterministico
            for (int32_t y = 0; y < 512; ++y) {
                for (int32_t x = 0; x < 512; ++x) {
                    uint8_t r = static_cast<uint8_t>((x * 7 + y * 13 + l * 29) % 256);
                    uint8_t g = static_cast<uint8_t>((x * 11 + y * 3 + l * 41) % 256);
                    uint8_t b = static_cast<uint8_t>((x * 5 + y * 17 + l * 23) % 256);
                    uint8_t a = static_cast<uint8_t>(40 + ((x + y + l * 11) % 216));
                    layer->Grid().SetPixel(x, y, Color32(r, g, b, a));
                }
            }
            canvas.InsertLayer(l, layer);
        }
        canvas.SetActiveLayerIndex(kLayers / 2);

        const std::vector<std::pair<int32_t, int32_t>> tiles = {
            {0, 0}, {1, 0}, {0, 1}, {1, 1}, {2, 1}, {1, 2}
        };

        Renderer serial_renderer(1);
        std::vector<QImage> reference(tiles.size());
        std::vector<uint8_t> reference_content;
        {
            std::vector<QImage*> ptrs;
            for (auto& img : reference) ptrs.push_back(&img);
            reference_content = CompositeTilesInto(serial_renderer, canvas, tiles, ptrs);
        }

        for (size_t workers : {2u, 3u, 4u, 8u}) {
            Renderer parallel_renderer(workers);
            std::vector<QImage> images(tiles.size());
            std::vector<QImage*> ptrs;
            for (auto& img : images) ptrs.push_back(&img);
            const std::vector<uint8_t> content = CompositeTilesInto(parallel_renderer, canvas, tiles, ptrs);
            assert(content == reference_content);

            int64_t diff = 0;
            for (size_t t = 0; t < tiles.size(); ++t) {
                assert(!images[t].isNull());
                // Ladrilho sem conteudo nao e escrito pelo compositor: a imagem fica com memoria nao
                // inicializada e compara-la dava falha intermitente (visto no Wine: "4 pixels").
                if (content[t] == 0) {
                    continue;
                }
                for (int y = 0; y < Tile::SIZE; ++y) {
                    for (int x = 0; x < Tile::SIZE; ++x) {
                        if (images[t].pixel(x, y) != reference[t].pixel(x, y)) {
                            ++diff;
                        }
                    }
                }
            }
            if (diff != 0) {
                std::cerr << "FALHA: " << workers << " trabalhadores divergiu em "
                          << diff << " pixels!" << std::endl;
            }
            assert(diff == 0);
        }

        std::cout << " -> SUCESSO: 0 px de diferenca entre 1, 2, 3, 4 e 8 trabalhadores!" << std::endl;
    }

    // Teste 5: CompositeRect paralelo cobre exatamente o retangulo pedido
    {
        std::cout << "[Teste 5] CompositeRect paralelo respeita limites e bordas da folha..." << std::endl;

        Canvas canvas(600, 600, 300.0);
        Layer* layer = canvas.ActiveLayer();
        assert(layer != nullptr);
        for (int32_t y = 0; y < 600; ++y) {
            for (int32_t x = 0; x < 600; ++x) {
                layer->Grid().SetPixel(x, y, Color32(10, 200, 30, 255));
            }
        }

        const RectI rect(100, 100, 500, 500);
        QImage image(600, 600, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);

        Renderer renderer(4);
        CompositeRect(renderer, canvas, image, rect);

        // Dentro do retangulo: preenchido
        for (int32_t y = rect.y0; y < rect.y1; y += 37) {
            for (int32_t x = rect.x0; x < rect.x1; x += 41) {
                assert(qAlpha(image.pixel(x, y)) > 0);
            }
        }
        // Fora do retangulo: intacto (transparente)
        assert(qAlpha(image.pixel(50, 50)) == 0);
        assert(qAlpha(image.pixel(550, 300)) == 0);
        assert(qAlpha(image.pixel(300, 550)) == 0);

        std::cout << " -> SUCESSO: retangulo composto sem tocar fora dos limites!" << std::endl;
    }

    // Teste 6: recompor só o retângulo sujo dá a mesma imagem que recompor o ladrilho inteiro
    {
        std::cout << "[Teste 6] Composição parcial do ladrilho é bit-exata com a completa..." << std::endl;
        constexpr size_t kNumLayers = 5;
        constexpr int32_t kWidth = 600;    // 3 x 3 ladrilhos, os da borda cortados pela folha
        constexpr int32_t kHeight = 520;
        const BlendMode modes[kNumLayers] = {
            BlendMode::Normal, BlendMode::Multiply, BlendMode::Normal, BlendMode::Screen, BlendMode::Overlay
        };
        const float opacities[kNumLayers] = { 1.0f, 0.75f, 0.6f, 0.85f, 0.5f };
        const RectI dirty(200, 180, 330, 300);   // cruza quatro ladrilhos

        uint32_t seed = 4242u;
        const auto next_byte = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<uint8_t>(seed >> 24);
        };
        const auto noise_pixel = [&next_byte]() {
            const uint8_t r = next_byte();
            const uint8_t g = next_byte();
            const uint8_t b = next_byte();
            return Color32(r, g, b, next_byte());
        };

        for (size_t active = 0; active < kNumLayers; ++active) {
            for (const bool cold_cache : {false, true}) {
                Canvas canvas(kWidth, kHeight, 300.0);
                canvas.ClearLayers();
                for (size_t l = 0; l < kNumLayers; ++l) {
                    auto layer = std::make_shared<Layer>("Layer " + std::to_string(l), LayerType::Raster);
                    layer->SetId(canvas.NextLayerId());
                    layer->SetBlendMode(modes[l]);
                    layer->SetOpacity(opacities[l]);
                    for (int32_t y = 0; y < kHeight; ++y) {
                        for (int32_t x = 0; x < kWidth; ++x) {
                            layer->Grid().SetPixel(x, y, noise_pixel());
                        }
                    }
                    canvas.InsertLayer(l, layer);
                }
                canvas.GetLayer(1)->SetLayerColorEnabled(true);
                canvas.GetLayer(1)->SetLayerColor(Color32(200, 40, 90, 255));
                canvas.GetLayer(2)->SetClippingGroup(true);
                canvas.GetLayer(3)->EnableMask(true);
                for (int32_t y = 0; y < kHeight; ++y) {
                    for (int32_t x = 0; x < kWidth; ++x) {
                        canvas.GetLayer(3)->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, next_byte()));
                    }
                }
                canvas.SetActiveLayerIndex(active);

                std::vector<std::pair<int32_t, int32_t>> tiles;
                for (int32_t ty = 0; ty <= (kHeight - 1) / Tile::SIZE; ++ty) {
                    for (int32_t tx = 0; tx <= (kWidth - 1) / Tile::SIZE; ++tx) {
                        tiles.push_back({tx, ty});
                    }
                }
                const auto pointers_to = [](std::vector<QImage>& images) {
                    std::vector<QImage*> pointers;
                    for (QImage& image : images) {
                        pointers.push_back(&image);
                    }
                    return pointers;
                };

                // A tela já tem a composição inteira, como o cache de ladrilhos do canvas.
                Renderer renderer(2);
                std::vector<QImage> screen(tiles.size());
                CompositeTilesInto(renderer, canvas, tiles, pointers_to(screen));

                // "Traço": muda pixels da camada ativa só dentro de `dirty`.
                Layer* painted = canvas.GetLayer(active);
                for (int32_t y = dirty.y0; y < dirty.y1; ++y) {
                    for (int32_t x = dirty.x0; x < dirty.x1; ++x) {
                        painted->Grid().SetPixel(x, y, noise_pixel());
                    }
                }
                painted->BumpRevision();
                if (cold_cache) {
                    renderer.InvalidateProjectionCaches();
                }

                Renderer reference_renderer(1);
                std::vector<QImage> reference(tiles.size());
                CompositeTilesInto(reference_renderer, canvas, tiles, pointers_to(reference));

                // Retângulo curto demais deixa pixel velho: prova que só o trecho pedido é recomposto.
                std::vector<QImage> short_screen = screen;
                const std::vector<RectI> short_rects(tiles.size(), RectI(dirty.x0, dirty.y0, dirty.x1, dirty.y0 + 8));
                CompositeTilesInto(renderer, canvas, tiles, pointers_to(short_screen), &short_rects);
                assert(short_screen != reference);

                const std::vector<RectI> rects(tiles.size(), dirty);
                CompositeTilesInto(renderer, canvas, tiles, pointers_to(screen), &rects);
                assert(screen == reference);
            }
        }
        std::cout << " -> SUCESSO: trecho recomposto igual ao ladrilho inteiro, com cache quente e frio!" << std::endl;
    }

    // Teste 7: o retângulo sujo que o motor informa cobre todo pixel que o passo do traço alterou
    {
        std::cout << "[Teste 7] LastDirtyTileRects cobre tudo o que cada passo do traço pinta..." << std::endl;
        constexpr int32_t kWidth = 700;
        constexpr int32_t kHeight = 600;
        constexpr int kEvents = 24;

        std::vector<BrushPreset> presets;
        AppendDefaultBrushPresets(presets);
        std::vector<BrushParams> variants;
        for (const BrushPreset& preset : presets) {
            variants.push_back(preset.params);
        }
        BrushParams spray = presets.front().params;
        spray.size = 40;
        spray.scatter = 1;
        spray.dab_count = 3;
        spray.size_jitter = 1;
        variants.push_back(spray);
        BrushParams sketch = presets.front().params;
        sketch.sketch = true;
        variants.push_back(sketch);
        BrushParams wide = presets.front().params;
        wide.size = 300;   // cobre ladrilhos inteiros (atalho de miolo cheio)
        variants.push_back(wide);

        const auto tile_pixels = [](const SparseGrid& grid, int32_t tx, int32_t ty) {
            const Tile* tile = grid.GetTile(tx, ty);
            return tile ? tile->Data() : nullptr;
        };

        for (const BrushParams& params : variants) {
            Canvas canvas(kWidth, kHeight, 300.0);
            Layer* layer = canvas.ActiveLayer();
            uint32_t seed = 99u;
            for (int32_t y = 0; y < kHeight; ++y) {
                for (int32_t x = 0; x < kWidth; ++x) {
                    seed = seed * 1664525u + 1013904223u;
                    layer->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(seed >> 8), static_cast<uint8_t>(seed >> 16),
                                                         static_cast<uint8_t>(seed >> 24), (x / 90 % 2) ? 255 : 120));
                }
            }

            BrushEngine engine;
            engine.SetParams(params);
            engine.SetActiveColor(Color32(230, 40, 40, 255));

            size_t changed_pixels = 0;
            const auto step_and_check = [&](const std::function<void()>& step) {
                const SparseGrid before = layer->Grid();
                step();
                const auto& dirty_tiles = engine.LastDirtyTiles();
                const auto& dirty_rects = engine.LastDirtyTileRects();
                assert(dirty_tiles.size() == dirty_rects.size());
                for (int32_t ty = 0; ty <= (kHeight - 1) / Tile::SIZE; ++ty) {
                    for (int32_t tx = 0; tx <= (kWidth - 1) / Tile::SIZE; ++tx) {
                        const Color32* old_pixels = tile_pixels(before, tx, ty);
                        const Color32* new_pixels = tile_pixels(layer->Grid(), tx, ty);
                        if (old_pixels && new_pixels && std::memcmp(old_pixels, new_pixels, Tile::BYTE_SIZE) == 0) {
                            continue;
                        }
                        const auto reported = std::find(dirty_tiles.begin(), dirty_tiles.end(), std::make_pair(tx, ty));
                        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                            const Color32 old_pixel = old_pixels ? old_pixels[i] : Color32::Transparent();
                            const Color32 new_pixel = new_pixels ? new_pixels[i] : Color32::Transparent();
                            if (old_pixel == new_pixel) {
                                continue;
                            }
                            const int32_t x = tx * Tile::SIZE + static_cast<int32_t>(i % Tile::SIZE);
                            const int32_t y = ty * Tile::SIZE + static_cast<int32_t>(i / Tile::SIZE);
                            ++changed_pixels;
                            assert(reported != dirty_tiles.end());
                            assert(dirty_rects[static_cast<size_t>(reported - dirty_tiles.begin())].Contains(x, y));
                            // O retângulo do passo (o que a tela repinta) também cobre o pixel.
                            assert(engine.LastDirtyRect().Contains(x, y));
                        }
                    }
                }
            };

            for (int i = 0; i < kEvents; ++i) {
                const double t = static_cast<double>(i) / kEvents;
                const StrokePoint point(Vec2(60.0 + 560.0 * t, 80.0 + 420.0 * t + 40.0 * std::sin(t * 9.0)),
                                        0.35 + 0.6 * t, 0.0, 0.0, i * 8.0);
                step_and_check([&]() {
                    if (i == 0) {
                        engine.BeginStroke(canvas, point);
                    } else {
                        engine.UpdateStroke(canvas, point);
                    }
                });
            }
            step_and_check([&]() { engine.EndStroke(canvas); });
            assert(changed_pixels > 0);   // o traço pintou: a conferência acima não passou no vazio
        }
        std::cout << " -> SUCESSO: nenhum pixel alterado fora do retângulo informado!" << std::endl;
    }

    // Teste 8: um item só roda em quem chamou, com o índice do trabalhador dono; vários vão ao pool
    {
        std::cout << "[Teste 8] Pool: item unico em linha, com o indice do dono..." << std::endl;
        constexpr size_t kWorkers = 4;
        constexpr size_t kOwner = 7;   // 7 % 4 = trabalhador 3
        TileCompositorPool pool(kWorkers);
        const std::thread::id caller = std::this_thread::get_id();

        size_t seen_worker = kWorkers;
        std::thread::id seen_thread;
        pool.RunAffine(1, [](size_t) { return kOwner; }, [&](size_t worker, size_t item) {
            assert(item == 0);
            seen_worker = worker;
            seen_thread = std::this_thread::get_id();
        });
        assert(seen_worker == kOwner % kWorkers);
        assert(seen_thread == caller);

        seen_worker = kWorkers;
        pool.Run(1, [&](size_t worker, size_t) {
            seen_worker = worker;
            seen_thread = std::this_thread::get_id();
        });
        assert(seen_worker == 0 && seen_thread == caller);

        // Vários itens: cada um exatamente uma vez, por um trabalhador válido. O dono começa pelos
        // próprios itens, mas quem fica livre ajuda (roubo de trabalho), então não dá para exigir
        // que cada item rode no dono.
        constexpr size_t kItems = 9;
        std::vector<std::atomic<int>> runs(kItems);
        std::vector<std::atomic<size_t>> ran_on(kItems);
        for (auto& worker : ran_on) {
            worker = kWorkers;
        }
        pool.RunAffine(kItems, [](size_t item) { return item; }, [&](size_t worker, size_t item) {
            ++runs[item];
            ran_on[item] = worker;
        });
        for (size_t item = 0; item < kItems; ++item) {
            assert(runs[item] == 1);
            assert(ran_on[item] < kWorkers);
        }
        std::cout << " -> SUCESSO: item unico sem acordar o pool; varios itens, cada um uma vez!" << std::endl;
    }

    // Teste 9: partição toda de um dono só: os outros trabalhadores ajudam em vez de ficar parados
    {
        std::cout << "[Teste 9] Pool: trabalhador livre ajuda na particao do outro..." << std::endl;
        constexpr size_t kWorkers = 4;
        constexpr size_t kItems = 32;
        constexpr size_t kOnlyOwner = 2;
        constexpr auto kHelpTimeout = std::chrono::seconds(30);
        TileCompositorPool pool(kWorkers);

        std::mutex mutex;
        std::condition_variable someone_else_came;
        std::vector<int> runs(kItems, 0);
        std::vector<bool> worked(kWorkers, false);
        size_t distinct_workers = 0;
        bool timed_out = false;

        // Cada item espera até um segundo trabalhador aparecer: sem roubo, o dono ficaria sozinho
        // (e o teste acusaria pelo tempo esgotado em vez de travar).
        pool.RunAffine(kItems, [](size_t) { return kOnlyOwner; }, [&](size_t worker, size_t item) {
            std::unique_lock<std::mutex> lock(mutex);
            ++runs[item];
            if (!worked[worker]) {
                worked[worker] = true;
                ++distinct_workers;
                someone_else_came.notify_all();
            }
            if (!someone_else_came.wait_for(lock, kHelpTimeout, [&] { return distinct_workers >= 2; })) {
                timed_out = true;
            }
        });

        assert(!timed_out);
        assert(distinct_workers >= 2);
        for (size_t item = 0; item < kItems; ++item) {
            assert(runs[item] == 1);
        }
        std::cout << " -> SUCESSO: " << distinct_workers << " trabalhadores dividiram a particao de um dono!" << std::endl;
    }

    std::cout << "=== TODOS OS TESTES DE LADRILHO E PROJEÇÃO PASSARAM COM SUCESSO! ===" << std::endl;
    return 0;
}
