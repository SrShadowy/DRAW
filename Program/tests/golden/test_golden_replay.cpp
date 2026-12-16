#include "../../src/core/canvas/canvas.hpp"
#include "../../src/brush/brush_engine.hpp"
#include "../../src/brush/stroke_session.hpp"
#include "../../src/io/image_exporter.hpp"
#include "../../src/ui/qt_bridge/qt_raster_codec.hpp"
#include "../../src/core/base/logger.hpp"
#include <QGuiApplication>
#include <QImage>
#include <iostream>
#include <fstream>
#include <vector>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <cstdlib>

namespace fs = std::filesystem;

// Os goldens foram gravados quando o papel nunca entrava na exportação (o compositor o apagava; a
// F42a corrigiu). Pedir "sem papel" reproduz os mesmos bytes: o golden confere o pincel, não o papel.
constexpr bool kGoldenWithoutPaper = false;
using namespace Draw;

// Gera um traço curvo canônico com variação senoidal suave de pressão e timestamps
static RecordedStroke GenerateCanonicalStroke(BrushPaintMode mode, Color32 color, double size, StabilizerLevel stab) {
    RecordedStroke stroke;
    stroke.params.mode = mode;
    stroke.params.size = size;
    stroke.params.stabilizer = stab;
    stroke.params.density = 1.0;
    stroke.params.hardness = 0.8;
    stroke.params.spacing = 0.08;

    if (mode == BrushPaintMode::Brush) {
        stroke.params.color_blending = 0.5;
        stroke.params.dilution = 0.2;
        stroke.params.persistence = 0.7;
    } else if (mode == BrushPaintMode::WaterColor) {
        stroke.params.color_blending = 0.7;
        stroke.params.dilution = 0.5;
        stroke.params.persistence = 0.6;
    } else if (mode == BrushPaintMode::Marker) {
        stroke.params.density = 0.4;
    }

    stroke.color = color;
    stroke.target_layer_id = 1;

    const int kNumPoints = 50;
    for (int i = 0; i <= kNumPoints; ++i) {
        double t = static_cast<double>(i) / static_cast<double>(kNumPoints);
        double x = 40.0 + 220.0 * t + 25.0 * std::sin(t * 3.141592653589793 * 2.0);
        double y = 50.0 + 180.0 * t + 35.0 * std::cos(t * 3.141592653589793 * 2.0);
        double pressure = 0.2 + 0.8 * std::sin(t * 3.141592653589793);
        double tilt = 0.1 * std::sin(t * 3.141592653589793);
        double azimuth = t * 3.141592653589793;
        double timestamp = t * 800.0; // 0ms a 800ms

        stroke.points.emplace_back(Vec2(x, y), pressure, tilt, azimuth, timestamp);
    }

    return stroke;
}

// Cria uma sessão canônica para um modo específico (com traço preparatório para modos de mistura/borrão)
static StrokeSession CreateCanonicalSession(BrushPaintMode mode) {
    StrokeSession session;
    session.canvas_width = 320;
    session.canvas_height = 280;
    session.paper_color = Color32(245, 245, 245, 255);

    // Para modos como Eraser, Blur, Smudge, Brush e WaterColor, adicionar primeiro um traço de fundo
    if (mode == BrushPaintMode::Eraser || mode == BrushPaintMode::Blur || 
        mode == BrushPaintMode::Smudge || mode == BrushPaintMode::WaterColor ||
        mode == BrushPaintMode::Brush) {
        RecordedStroke bg_stroke = GenerateCanonicalStroke(
            BrushPaintMode::Color, Color32(30, 80, 200, 255), 35.0, StabilizerLevel::Off);
        // Translação horizontal para o fundo
        for (auto& pt : bg_stroke.points) {
            pt.pos.x += 20.0;
        }
        session.strokes.push_back(std::move(bg_stroke));
    }

    Color32 mode_color(220, 40, 40, 255);
    double size = 20.0;
    StabilizerLevel stab = StabilizerLevel::L5;

    if (mode == BrushPaintMode::BinaryPen) {
        mode_color = Color32(0, 0, 0, 255);
        stab = StabilizerLevel::Off;
        size = 10.0;
    } else if (mode == BrushPaintMode::Marker) {
        mode_color = Color32(200, 30, 160, 255);
        size = 24.0;
    } else if (mode == BrushPaintMode::Eraser) {
        size = 25.0;
    } else if (mode == BrushPaintMode::Blur || mode == BrushPaintMode::Smudge) {
        size = 22.0;
    }

    session.strokes.push_back(GenerateCanonicalStroke(mode, mode_color, size, stab));
    return session;
}

// Lê bytes completos de um arquivo do disco
// Compara os PIXELS, nao os bytes do arquivo: o PNG comprimido muda com a versao do zlib/libpng
// (medido: Linux e Windows gravam arquivos diferentes para a MESMA imagem, 0 pixel de diferenca).
static bool SamePixels(const std::string& path_a, const std::string& path_b) {
    const QImage a = QImage(QString::fromStdString(path_a)).convertToFormat(QImage::Format_RGBA8888);
    const QImage b = QImage(QString::fromStdString(path_b)).convertToFormat(QImage::Format_RGBA8888);
    if (a.isNull() || b.isNull() || a.size() != b.size()) {
        return false;
    }
    const size_t row_bytes = static_cast<size_t>(a.width()) * 4;
    for (int y = 0; y < a.height(); ++y) {
        if (std::memcmp(a.constScanLine(y), b.constScanLine(y), row_bytes) != 0) {
            return false;
        }
    }
    return true;
}

static std::vector<uint8_t> ReadBinaryFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return {};
    auto size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(size);
    file.read(reinterpret_cast<char*>(buf.data()), size);
    return buf;
}

static const char* ModeName(BrushPaintMode mode) {
    switch (mode) {
        case BrushPaintMode::Color: return "color";
        case BrushPaintMode::Brush: return "brush";
        case BrushPaintMode::WaterColor: return "watercolor";
        case BrushPaintMode::Marker: return "marker";
        case BrushPaintMode::BinaryPen: return "binary";
        case BrushPaintMode::Eraser: return "eraser";
        case BrushPaintMode::Blur: return "blur";
        case BrushPaintMode::Smudge: return "smudge";
        default: return "unknown";
    }
}

int main(int argc, char* argv[]) {
    // Força plataforma offscreen no Qt para execução headless
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    RegisterQtRasterCodec();

    // Referencias: SO os goldens versionados (somente leitura). Saidas temporarias: fora da arvore
    // de codigo. Referencia ausente e FALHA — gerar dentro do teste faz o motor comparar consigo mesmo.
    const std::string golden_dir = DRAW_TEST_GOLDEN_DIR;
    if (!fs::is_directory(golden_dir)) {
        std::cerr << "ERRO: pasta de goldens nao encontrada: " << golden_dir << std::endl;
        return 1;
    }
    const fs::path work_path = fs::temp_directory_path() / "draw_golden_replay";
    fs::create_directories(work_path);
    const std::string work_dir = work_path.string();

    std::vector<BrushPaintMode> all_modes = {
        BrushPaintMode::Color,
        BrushPaintMode::Brush,
        BrushPaintMode::WaterColor,
        BrushPaintMode::Marker,
        BrushPaintMode::BinaryPen,
        BrushPaintMode::Eraser,
        BrushPaintMode::Blur,
        BrushPaintMode::Smudge
    };

    std::cout << "=== DRAW Studio: Suíte de Testes de Determinismo e Golden Replay ===" << std::endl;

    bool all_passed = true;

    // Teste 1: Determinismo estrito — 10 execuções de replay produzem PNG idêntico byte a byte
    std::cout << "\n[Teste 1] Verificando determinismo byte-a-byte em 10 execuções..." << std::endl;
    {
        StrokeSession test_session = CreateCanonicalSession(BrushPaintMode::Color);
        std::string run_ref_path = work_dir + "/temp_run_ref.png";

        // Execução 1 (Referência)
        {
            Canvas canvas(test_session.canvas_width, test_session.canvas_height);
            BrushEngine engine;
            ReplayStrokeSession(test_session, canvas, engine);
            ImageExporter::Export(run_ref_path, canvas, kGoldenWithoutPaper);
        }
        auto ref_bytes = ReadBinaryFile(run_ref_path);
        if (ref_bytes.empty()) {
            std::cerr << "ERRO: Falha ao gerar imagem de referência temporária!" << std::endl;
            return 1;
        }

        bool runs_identical = true;
        for (int r = 2; r <= 10; ++r) {
            std::string run_path = work_dir + "/temp_run_" + std::to_string(r) + ".png";
            Canvas canvas(test_session.canvas_width, test_session.canvas_height);
            BrushEngine engine;
            ReplayStrokeSession(test_session, canvas, engine);
            ImageExporter::Export(run_path, canvas, kGoldenWithoutPaper);

            auto cur_bytes = ReadBinaryFile(run_path);
            if (cur_bytes.size() != ref_bytes.size() || 
                std::memcmp(cur_bytes.data(), ref_bytes.data(), ref_bytes.size()) != 0) {
                std::cerr << "FALHA: Execução " << r << " divergiu byte-a-byte da execução 1!" << std::endl;
                runs_identical = false;
                break;
            }
            fs::remove(run_path);
        }
        fs::remove(run_ref_path);

        if (runs_identical) {
            std::cout << " -> SUCESSO: 10/10 execuções foram 100% idênticas byte a byte!" << std::endl;
        } else {
            all_passed = false;
        }
    }

    // Teste 2: Drift Check — repetição 100x sem desvio acumulado
    std::cout << "\n[Teste 2] Verificando ausência de drift em 100 repetições..." << std::endl;
    {
        StrokeSession test_session = CreateCanonicalSession(BrushPaintMode::Brush);
        std::string run1_path = work_dir + "/temp_drift_1.png";
        std::string run100_path = work_dir + "/temp_drift_100.png";

        // Execução 1
        {
            Canvas canvas(test_session.canvas_width, test_session.canvas_height);
            BrushEngine engine;
            ReplayStrokeSession(test_session, canvas, engine);
            ImageExporter::Export(run1_path, canvas, kGoldenWithoutPaper);
        }
        // Execução 100 (100 repetições sequenciais)
        {
            Canvas canvas(test_session.canvas_width, test_session.canvas_height);
            BrushEngine engine;
            for (int i = 0; i < 100; ++i) {
                if (i > 0) {
                    canvas.ClearLayers();
                }
                ReplayStrokeSession(test_session, canvas, engine);
            }
            ImageExporter::Export(run100_path, canvas, kGoldenWithoutPaper);
        }

        auto bytes1 = ReadBinaryFile(run1_path);
        auto bytes100 = ReadBinaryFile(run100_path);
        fs::remove(run1_path);
        fs::remove(run100_path);

        if (bytes1.size() == bytes100.size() && 
            std::memcmp(bytes1.data(), bytes100.data(), bytes1.size()) == 0) {
            std::cout << " -> SUCESSO: Execução 1 e 100 são estritamente idênticas (sem drift)!" << std::endl;
        } else {
            std::cerr << "FALHA: Drift detectado após 100 repetições!" << std::endl;
            all_passed = false;
        }
    }

    // Teste 3: Golden Images para todos os 8 modos canônicos de pincel
    // F13/E4 (2026-12-05): goldens auditados e regenerados. color/marker/eraser/blur mudaram no
    // commit 5421344 (truncamento -> quantizacao com dither, sem vies); smudge tambem pela reescrita
    // da F13. Regenerar so com auditoria: causa (commit) + medicao antes/depois no ROADMAP.
    std::cout << "\n[Teste 3] Validando os 8 modos canônicos de pincel contra Golden Images..." << std::endl;
    for (auto mode : all_modes) {
        std::string name = ModeName(mode);
        std::string stroke_path = golden_dir + "/" + name + ".stroke";
        std::string ref_png_path = golden_dir + "/" + name + "_golden.png";

        if (!fs::exists(stroke_path) || !fs::exists(ref_png_path)) {
            std::cerr << " -> Modo [" << name << "]: FALHA (referencia versionada ausente: "
                      << (fs::exists(stroke_path) ? ref_png_path : stroke_path) << ")" << std::endl;
            all_passed = false;
            continue;
        }

        StrokeSession loaded_session;
        if (!LoadStrokeSession(stroke_path, loaded_session)) {
            std::cerr << "FALHA: Não foi possível carregar " << stroke_path << std::endl;
            all_passed = false;
            continue;
        }

        std::string out_png = work_dir + "/" + name + "_atual.png";
        Canvas canvas(loaded_session.canvas_width, loaded_session.canvas_height);
        BrushEngine engine;
        ReplayStrokeSession(loaded_session, canvas, engine);
        ImageExporter::Export(out_png, canvas, kGoldenWithoutPaper);

        if (SamePixels(out_png, ref_png_path)) {
            std::cout << " -> Modo [" << name << "]: PASSED (100% pixel match)" << std::endl;
            fs::remove(out_png);
        } else {
            // A saida divergente fica para a auditoria (imagem antiga x nova lado a lado).
            std::cerr << " -> Modo [" << name << "]: FALHA (divergência detectada; saída atual em "
                      << out_png << ")" << std::endl;
            all_passed = false;
        }
    }

    if (all_passed) {
        std::cout << "\n=============================================" << std::endl;
        std::cout << " TODOS OS TESTES DE DETERMINISMO FORAM APROVADOS!" << std::endl;
        std::cout << "=============================================" << std::endl;
        return 0;
    } else {
        std::cerr << "\nFALHA: Um ou mais testes de determinismo falharam!" << std::endl;
        return 1;
    }
}
