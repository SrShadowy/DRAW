// Sonda de medição (não é teste do CTest): abrir o DRAW com uma biblioteca grande de pincéis. Mostra o
// tempo e a memória de carregar os pincéis, de abrir a janela inteira e de gravar depois de mudar um, e
// quanto a paleta demora para mostrar uma mudança.
// Rodar em dois passos, para a memória medida ser só a de quem abre:
//   brush_library_probe criar <pasta> [pincéis]     (padrão 400; ponta de 512 px e textura de 256 px)
//   brush_library_probe abrir <pasta>
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/io/brush_store.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/brush/brush_stroke_thumbnail.hpp"
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"

#include <QApplication>
#include <QLineEdit>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultBrushes = 400;
constexpr int kTipSide = 512;
constexpr int kTextureSide = 256;
constexpr int kSettleMs = 300;
constexpr int kPaletteRounds = 11;

using Clock = std::chrono::steady_clock;

double Since(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

// Memória residente do processo, em MB (0 fora do Linux).
double ResidentMb() {
    std::ifstream status("/proc/self/status");
    std::string word;
    while (status >> word) {
        if (word == "VmRSS:") {
            double kb = 0;
            status >> kb;
            return kb / 1024;
        }
    }
    return 0;
}

// Cerdas com grão: comprime como uma ponta escaneada, nem lisa nem ruído puro.
std::shared_ptr<BrushTip> GrainyMask(int side, uint32_t seed) {
    std::vector<uint8_t> mask(static_cast<size_t>(side) * side);
    uint32_t state = seed * 2654435761u + 1;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            state = state * 1664525u + 1013904223u;
            const double dx = (2.0 * x - side) / side;
            const double dy = (2.0 * y - side) / side;
            const double fade = std::max(0.0, 1.0 - dx * dx - dy * dy);
            const double bristle = 0.5 + 0.5 * std::sin(x * 0.3 + seed);
            const double grain = 0.85 + 0.15 * ((state >> 28) / 15.0);
            mask[static_cast<size_t>(y) * side + x] = static_cast<uint8_t>(255 * fade * bristle * grain);
        }
    }
    return BrushTip::FromMask(side, side, std::move(mask));
}

int Create(const std::string& folder, int count) {
    std::vector<BrushPreset> presets;
    for (int i = 0; i < count; ++i) {
        BrushPreset preset;
        preset.id = "sonda_" + std::to_string(i);
        preset.name = "Pincel da sonda " + std::to_string(i);
        preset.category = "Custom";
        preset.params.size = 20 + i % 100;
        preset.params.custom_tip = GrainyMask(kTipSide, static_cast<uint32_t>(i));
        preset.params.texture = GrainyMask(kTextureSide, static_cast<uint32_t>(i + count));
        presets.push_back(preset);
    }
    return SaveBrushStore(BrushStoreDirectory(folder), presets) ? EXIT_SUCCESS : EXIT_FAILURE;
}

// Mediana de várias rodadas: da mudança até a paleta estar pintada de novo.
double MedianMs(const std::function<void(int)>& change) {
    std::vector<double> times;
    for (int round = 0; round < kPaletteRounds; ++round) {
        const auto start = Clock::now();
        change(round);
        QApplication::processEvents();
        times.push_back(Since(start));
    }
    std::nth_element(times.begin(), times.begin() + kPaletteRounds / 2, times.end());
    return times[kPaletteRounds / 2];
}

void MeasurePalette() {
    BrushPaletteWidget palette;
    palette.SetCategoryFilter(ToolCategory::Brush);
    palette.resize(240, 400);
    palette.show();
    QApplication::processEvents();
    auto* search = palette.findChild<QLineEdit*>(QStringLiteral("brushPaletteSearch"));
    const double refresh = MedianMs([&](int) { palette.RefreshPresets(); });
    const double letter = MedianMs([&](int round) { search->setText(round % 2 ? "pin" : "pinc"); });
    // Ida e volta na mesma rodada: estreitar é barato, voltar a mostrar todos é o caro.
    const double narrow = MedianMs([&](int) {
        search->setText("sonda 39");
        QApplication::processEvents();
        search->clear();
    });
    const double topic = MedianMs([&](int) {
        palette.SetCategoryFilter(ToolCategory::Eraser);
        QApplication::processEvents();
        palette.SetCategoryFilter(ToolCategory::Brush);
    });
    std::printf("paleta (mediana) | atualizar %.1f ms | digitar uma letra %.1f ms | estreitar e limpar a busca %.1f ms"
                " | ir a outro topico e voltar %.1f ms\n", refresh, letter, narrow, topic);
}

// Desenhar a prévia (carimbo e traço) de cada pincel de fábrica, e o mais caro deles.
void MeasurePreview() {
    std::vector<std::pair<double, std::string>> costs;
    std::vector<BrushPreset> defaults;
    AppendDefaultBrushPresets(defaults);
    for (const BrushPreset& preset : defaults) {
        BrushStrokeThumbnail preview;
        preview.SetCompact();   // como na paleta
        preview.SetParams(preset.params);
        costs.emplace_back(MedianMs([&](int) { preview.RenderNow(); }), preset.name);
    }
    std::sort(costs.begin(), costs.end());
    std::printf("previa do pincel | mediana %.1f ms | mais caro %.1f ms (%s)\n", costs[costs.size() / 2].first,
                costs.back().first, costs.back().second.c_str());
}

int Open() {
    const double rss_start = ResidentMb();
    const auto t0 = Clock::now();
    BrushManager& manager = BrushManager::Instance();
    const double load_ms = Since(t0);
    const double rss_loaded = ResidentMb();
    const auto t1 = Clock::now();
    StartMain window;
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();
    const double window_ms = Since(t1);
    DrawTest::PumpEventsFor(kSettleMs);
    const double rss_window = ResidentMb();
    const auto t2 = Clock::now();
    const size_t last = manager.PresetCount() - 1;
    BrushPreset changed = *manager.GetPreset(last);
    changed.params.size += 1;
    manager.UpdatePreset(last, changed);
    const double save_ms = Since(t2);
    std::printf("%zu pinceis | carregar %.1f ms, +%.0f MB | janela %.1f ms, +%.0f MB | 1a gravacao %.1f ms, +%.0f MB\n",
                manager.PresetCount(), load_ms, rss_loaded - rss_start, window_ms, rss_window - rss_loaded, save_ms,
                ResidentMb() - rss_window);
    window.hide();
    MeasurePalette();
    MeasurePreview();
    return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (argc < 3 || (mode != "criar" && mode != "abrir")) {
        std::fprintf(stderr, "uso: brush_library_probe criar <pasta> [pinceis] | abrir <pasta>\n");
        return EXIT_FAILURE;
    }
    // Pincéis, preferências e layout: tudo na pasta da sonda, nada do usuário.
    for (const char* name : {"XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "HOME"}) {
        qputenv(name, argv[2]);
    }
    BrushManager::SetConfigDirectory(argv[2]);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("brush_library_probe"));
    return mode == "criar" ? Create(argv[2], argc > 3 ? std::atoi(argv[3]) : kDefaultBrushes) : Open();
}
