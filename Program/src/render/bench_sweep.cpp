#include "bench_parts.hpp"
#include "renderer.hpp"
#include "../brush/brush_default_presets.hpp"
#include "../brush/brush_engine.hpp"
#include "../brush/brush_param_catalog.hpp"
#include "../core/base/logger.hpp"
#include "../core/canvas/canvas.hpp"
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

namespace Draw::BenchParts {

namespace {

// Ruído determinístico por pixel. O fundo texturizado não pode depender de RNG com estado: o mesmo
// cenário tem de produzir o mesmo documento em toda execução e em toda máquina.
uint32_t PixelNoise(int32_t x, int32_t y) noexcept {
    uint64_t h = (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) ^
                 static_cast<uint64_t>(static_cast<uint32_t>(y));
    h += 0x9e3779b97f4a7c15ULL;
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ULL;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebULL;
    return static_cast<uint32_t>(h ^ (h >> 31));
}

// Ondas lentas dão a cor de base (uma pintura em andamento não é plana); o ruído fino garante que
// dois pixels vizinhos nunca tenham a mesma cor. É o que separa este fundo do chapado: com o chapado
// o cache de codificação do dedo acerta quase 100% e o custo real de recodificar some do número.
// Quanto de ruído entra vem do cenário (`kUnderSmoothNoise`/`kUnderGranularNoise`, em `bench_parts.hpp`):
// paleta local pequena (o EncodeMemo acerta) contra foto granulada (cor quase única por pixel).
constexpr double kUnderWaveScale = 0.0137;
constexpr double kChannelMaxValue = 255.0;
// Forma da cor de base: duas ondas de frequência baixa. São números de composição do cenário, sem
// significado fora dele — só precisam ser os mesmos em toda execução (e são, por serem constantes).
constexpr double kWaveMiddle = 0.5;
constexpr double kWaveSineAmplitude = 0.25;
constexpr double kWaveCosineAmplitude = 0.2;
constexpr double kWaveSineScaleX = 3.1;
constexpr double kWaveSineScaleY = 0.7;
constexpr double kWaveCosineScaleY = 2.3;
constexpr double kWaveCosineScaleX = 1.1;
// Faixa de cor de cada canal e quanto a onda a desloca.
constexpr double kUnderRedBase = 30.0;
constexpr double kUnderRedWave = 200.0;
constexpr double kUnderGreenBase = 40.0;
constexpr double kUnderGreenWave = 150.0;
constexpr double kUnderBlueBase = 120.0;
constexpr double kUnderBlueWave = 90.0;
constexpr double kNoiseHalfRange = 0.5;
constexpr double kNoiseSpread = 2.0;
constexpr double kRoundOffset = 0.5;
constexpr uint8_t kOpaqueAlpha = 255;

void FillTexturedUnder(Canvas& canvas, int32_t width, int32_t height, double noise_amplitude) {
    for (int32_t ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < width; ++tx) {
            Tile* tile = canvas.ActiveLayer()->Grid().GetOrCreateTile(tx, ty);
            Color32* data = tile->Data();
            for (int32_t row = 0; row < Tile::SIZE; ++row) {
                const int32_t y = ty * Tile::SIZE + row;
                for (int32_t col = 0; col < Tile::SIZE; ++col) {
                    const int32_t x = tx * Tile::SIZE + col;
                    const double u = static_cast<double>(x) * kUnderWaveScale;
                    const double v = static_cast<double>(y) * kUnderWaveScale;
                    const double wave = kWaveMiddle +
                                        kWaveSineAmplitude * std::sin(u * kWaveSineScaleX + v * kWaveSineScaleY) +
                                        kWaveCosineAmplitude * std::cos(v * kWaveCosineScaleY - u * kWaveCosineScaleX);
                    const uint32_t noise = PixelNoise(x, y);
                    const auto channel = [noise, noise_amplitude](int shift, double base) noexcept {
                        const double n = static_cast<double>((noise >> shift) & 0xFFu) /
                                             kChannelMaxValue - kNoiseHalfRange;
                        const double value = base + n * (noise_amplitude * kNoiseSpread);
                        const double clamped = (value < 0.0) ? 0.0
                                             : (value > kChannelMaxValue ? kChannelMaxValue : value);
                        return static_cast<uint8_t>(clamped + kRoundOffset);
                    };
                    data[row * Tile::SIZE + col] =
                        Color32(channel(0, kUnderRedBase + wave * kUnderRedWave),
                                channel(8, kUnderGreenBase + (1.0 - wave) * kUnderGreenWave),
                                channel(16, kUnderBlueBase + wave * kUnderBlueWave), kOpaqueAlpha);
                }
            }
        }
    }
}

// Auditoria de pixel: grava a camada ativa em RGBA cru (largura × altura × 4, linha a linha, sem
// cabeçalho) para comparar duas variantes do motor fora do processo. É como se mede "quantos bytes
// do resultado mudam e quanto", não apenas se mudou.
void DumpActiveLayer(const Canvas& canvas, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        std::cerr << "Não foi possível gravar o canvas em " << path << std::endl;
        return;
    }
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    std::vector<Color32> row(static_cast<size_t>(width));
    for (int32_t y = 0; y < height; ++y) {
        const int32_t ty = y / Tile::SIZE;
        const int32_t row_in_tile = y % Tile::SIZE;
        for (int32_t tx = 0; tx * Tile::SIZE < width; ++tx) {
            const Tile* tile = canvas.ActiveLayer()->Grid().GetTile(tx, ty);
            const int32_t first = tx * Tile::SIZE;
            const int32_t count = std::min(Tile::SIZE, width - first);
            if (!tile) {
                std::fill_n(row.data() + first, count, Color32::Transparent());
                continue;
            }
            std::copy_n(tile->Data() + static_cast<size_t>(row_in_tile) * Tile::SIZE, count, row.data() + first);
        }
        out.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(width) * 4);
    }
}

} // namespace

BrushParams PresetParams(const std::string& id) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    return BrushParams{};
}

// Traço rápido de ponta a ponta com um pincel de fábrica no tamanho máximo: poucos eventos da caneta,
// cada um com muitos carimbos. É o caso que trava a tela (cada evento só volta quando todos os
// carimbos dele terminam). Folha pintada por inteiro, como um quadro em andamento.
int RunSweepBench(const std::string& preset_id, int width, int height, const std::string& name,
                  double size_px, int events, double texture_noise,
                  const std::string& dump_canvas_path) {
    constexpr double kEventMs = 8;
    constexpr int kPressurePercent = 80;   // caneta firme, sem chegar ao fundo
    constexpr int kFullPercent = 100;
    constexpr double kPressure = static_cast<double>(kPressurePercent) / kFullPercent;
    Logger::Instance().SetLogLevel(LogLevel::Warning);
    Canvas canvas(width, height);
    if (texture_noise > 0.0) {
        FillTexturedUnder(canvas, width, height, texture_noise);
    } else {
        for (int ty = 0; ty * Tile::SIZE < height; ++ty) {
            for (int tx = 0; tx * Tile::SIZE < width; ++tx) {
                Tile* tile = canvas.ActiveLayer()->Grid().GetOrCreateTile(tx, ty);
                std::fill_n(tile->Data(), Tile::PIXEL_COUNT,
                            Color32(static_cast<uint8_t>(40 + tx * 9), static_cast<uint8_t>(90 + ty * 7), 170, 255));
            }
        }
    }
    BrushParams params = PresetParams(preset_id);
    params.size = size_px;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(230, 40, 40, 255));

    std::vector<uint8_t> comp_buf(static_cast<size_t>(width) * height * 4, 0);
    TileSurface composite_surf{comp_buf.data(), width * 4, width, height, true};
    Renderer renderer;
    std::vector<double> dab_times;
    std::vector<double> comp_times;
    for (int i = 0; i <= events; ++i) {
        const double t = static_cast<double>(i) / events;
        const StrokePoint pt(Vec2(width * t, height * t), kPressure, 0, 0, i * kEventMs);
        const auto t0 = std::chrono::high_resolution_clock::now();
        if (i == 0) {
            engine.BeginStroke(canvas, pt);
        } else {
            engine.UpdateStroke(canvas, pt);
        }
        const auto t1 = std::chrono::high_resolution_clock::now();
        renderer.CompositeTiles(canvas, composite_surf, engine.LastDirtyTiles());
        const auto t2 = std::chrono::high_resolution_clock::now();
        dab_times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        comp_times.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
    }
    engine.EndStroke(canvas);
    std::cout << "Dabs: " << engine.StrokeDabCount() << "\n";
    Stats dab_stats = ComputeStats(dab_times);
    Stats comp_stats = ComputeStats(comp_times);
    PrintTable(name, dab_stats, comp_stats);
    if (!dump_canvas_path.empty()) {
        DumpActiveLayer(canvas, dump_canvas_path);
    }
    return 0;
}

} // namespace Draw::BenchParts
