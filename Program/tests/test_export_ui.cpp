// F42a/F42b — exportar com fundo transparente e camada por camada. A transparência é o compositor
// sem o papel; cada arquivo de camada é a camada sozinha como aparece (opacidade e máscara); a pilha
// dos arquivos recompõe a imagem; nada do documento muda; a escolha do diálogo é lembrada.

#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "io/image_exporter.hpp"
#include "io/layer_export.hpp"
#include "io/user_settings_io.hpp"
#include "ui/dialogs/export_dialog.hpp"
#include "ui/qt_bridge/qt_raster_codec.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QRadioButton>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace Draw;
using Draw::TestHash::HashCanvasPixels;

namespace {

constexpr int kW = 96;
constexpr int kH = 64;
constexpr int kAlpha = 3;
constexpr int kChannels = 4;
constexpr int kRoundingTolerance = 2;   // opacidade aplicada antes (arquivo) ou na mistura (app)

void FillRect(SparseGrid& grid, int x0, int y0, int x1, int y1, Color32 c) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            grid.SetPixel(x, y, c);
        }
    }
}

size_t At(int x, int y) {
    return (static_cast<size_t>(y) * kW + static_cast<size_t>(x)) * kChannels;
}

// Fundo, "Tinta" numa pasta "Grupo" (meia opacidade) e "Topo" oculta; "Tinta" tem máscara.
struct Doc {
    Canvas canvas{kW, kH, 300.0};
    Layer* back = nullptr;
    Layer* folder = nullptr;
    Layer* ink = nullptr;
    Layer* top = nullptr;
    Doc() {
        canvas.SetPaperColor(Color32(250, 240, 220, 255));
        back = canvas.GetLayer(0);
        back->SetName("Fundo");
        FillRect(back->Grid(), 0, 0, 40, kH, Color32(30, 60, 200, 255));
        folder = canvas.AddFolder("Grupo").get();
        folder->SetOpacity(0.5f);
        ink = canvas.AddLayer("Tinta", LayerType::Raster).get();
        ink->SetParentFolderId(folder->Id());
        FillRect(ink->Grid(), 20, 10, 80, 50, Color32(220, 30, 30, 255));
        ink->EnableMask(true);
        FillRect(ink->MaskGrid(), 60, 10, 80, 50, Color32(0, 0, 0, 255));
        top = canvas.AddLayer("Topo", LayerType::Raster).get();
        FillRect(top->Grid(), 0, 0, kW, kH, Color32(0, 0, 0, 255));
        top->SetVisible(false);
    }
};

void TestTransparentWholeImage() {
    std::cout << "[1] Fundo transparente = compositor sem o papel; com papel, o papel aparece\n";
    Doc doc;
    const RasterImageBuffer clear = ImageExporter::RenderToRgba(doc.canvas, false);
    const RasterImageBuffer paper = ImageExporter::RenderToRgba(doc.canvas, true);
    assert(clear.rgba8888[At(90, 60) + kAlpha] == 0);              // nada pintado: transparente
    assert(paper.rgba8888[At(90, 60) + kAlpha] == 255);            // papel
    assert(paper.rgba8888[At(90, 60)] == 250);
    assert(clear.rgba8888[At(5, 5) + kAlpha] == 255);              // pintado: opaco nos dois
}

void TestPlanScopesAndNames() {
    std::cout << "[2] Visíveis, todas, selecionadas; pasta vira prefixo; nome repetido ganha o id\n";
    Doc doc;
    auto visible = PlanLayerExport(doc.canvas, LayerExportScope::Visible, {});
    assert(visible.size() == 2 && visible[0].name == "Fundo" && visible[1].name == "Grupo - Tinta");
    auto all = PlanLayerExport(doc.canvas, LayerExportScope::All, {});
    assert(all.size() == 3 && all[2].name == "Topo");
    auto selected = PlanLayerExport(doc.canvas, LayerExportScope::Selected, {doc.folder->Id()});
    assert(selected.size() == 1 && selected[0].layer_id == doc.ink->Id());   // pasta leva o que tem dentro
    doc.top->SetName("Fundo");
    all = PlanLayerExport(doc.canvas, LayerExportScope::All, {});
    assert(all[2].name == "Fundo_" + std::to_string(doc.top->Id()));
    assert(SanitizeFileStem("a/b:c*?. ") == "a_b_c__");
    assert(SanitizeFileStem("...") == "Camada");
}

void TestLayerFileIsTheLayerAlone() {
    std::cout << "[3] Arquivo da camada: opacidade da pasta e máscara aplicadas, sem papel\n";
    Doc doc;
    const RasterImageBuffer ink = RenderLayerToRgba(doc.canvas, doc.ink->Id(), false);
    assert(ink.rgba8888[At(5, 60) + kAlpha] == 0);                        // fora da camada
    const int shown = ink.rgba8888[At(30, 20) + kAlpha];
    assert(std::abs(shown - 128) <= kRoundingTolerance);                  // meia opacidade da pasta
    assert(ink.rgba8888[At(70, 20) + kAlpha] < shown);                    // a máscara esconde
    const RasterImageBuffer with_paper = RenderLayerToRgba(doc.canvas, doc.ink->Id(), true);
    assert(with_paper.rgba8888[At(5, 60) + kAlpha] == 255);
}

void TestLayersRecomposeTheImage() {
    std::cout << "[4] A pilha dos arquivos recompõe a imagem; o documento não muda\n";
    Doc doc;
    const uint64_t before = HashCanvasPixels(doc.canvas);
    const auto entries = PlanLayerExport(doc.canvas, LayerExportScope::Visible, {});
    Canvas rebuilt(kW, kH, 300.0);
    for (size_t i = 0; i < entries.size(); ++i) {
        const RasterImageBuffer image = RenderLayerToRgba(doc.canvas, entries[i].layer_id, false);
        Layer* layer = (i == 0) ? rebuilt.GetLayer(0) : rebuilt.AddLayer("x", LayerType::Raster).get();
        for (int y = 0; y < kH; ++y) {
            for (int x = 0; x < kW; ++x) {
                const uint8_t* p = &image.rgba8888[At(x, y)];
                if (p[kAlpha] != 0) {
                    layer->Grid().SetPixel(x, y, Color32(p[0], p[1], p[2], p[kAlpha]));
                }
            }
        }
    }
    const RasterImageBuffer expected = ImageExporter::RenderToRgba(doc.canvas, false);
    const RasterImageBuffer got = ImageExporter::RenderToRgba(rebuilt, false);
    for (size_t i = 0; i < expected.rgba8888.size(); ++i) {
        assert(std::abs(int(expected.rgba8888[i]) - int(got.rgba8888[i])) <= kRoundingTolerance);
    }
    assert(HashCanvasPixels(doc.canvas) == before);
}

void TestFilesOnDisk() {
    std::cout << "[5] Um PNG por camada na pasta, com prefixo; pasta inexistente falha sem parar\n";
    Doc doc;
    QTemporaryDir dir;
    assert(dir.isValid());
    const auto entries = PlanLayerExport(doc.canvas, LayerExportScope::All, {});
    const std::string folder = dir.path().toStdString();
    const LayerExportResult result = ExportLayersToFolder(doc.canvas, entries, folder, "desenho", ExportFormat::Png, true);
    assert(result.written == 3 && result.failed.empty());
    const QStringList files = QDir(dir.path()).entryList({"*.png"}, QDir::Files, QDir::Name);
    assert(files == QStringList({"desenho_Fundo.png", "desenho_Grupo - Tinta.png", "desenho_Topo.png"}));
    RasterImageBuffer read;
    assert(DecodeRasterImageFile(folder + "/desenho_Grupo - Tinta.png", read));
    assert(read.rgba8888 == RenderLayerToRgba(doc.canvas, doc.ink->Id(), false).rgba8888);
    const LayerExportResult missing =
        ExportLayersToFolder(doc.canvas, entries, folder + "/nao/existe", "", ExportFormat::Png, true);
    assert(missing.written == 0 && missing.failed.size() == 3);
}

void TestSettingsRoundTrip() {
    std::cout << "[6] A escolha do diálogo volta do settings.bin; padrão não grava nada\n";
    QTemporaryDir dir;
    const std::string path = dir.path().toStdString() + "/settings.bin";
    UserSettings settings;
    settings.export_options = {ExportFormat::Png, true, true, LayerExportScope::Selected};
    settings.input.pressure_curve = {{0, 0}, {0.3, 0.6}, {1, 1}};   // o apêndice anterior presente
    assert(UserSettingsIO::Save(path, settings));
    UserSettings loaded;
    assert(UserSettingsIO::Load(path, loaded));
    assert(loaded.export_options == settings.export_options);
    UserSettings plain;
    assert(UserSettingsIO::Save(path, plain));
    UserSettings plain_loaded;
    plain_loaded.export_options.per_layer = true;
    assert(UserSettingsIO::Load(path, plain_loaded));
    assert(plain_loaded.export_options == ExportSettings{});
}

void TestDialog() {
    std::cout << "[7] Diálogo: começa na última escolha; JPEG desliga a transparência\n";
    const ExportSettings initial{ExportFormat::Png, true, true, LayerExportScope::All};
    ExportDialog dialog(initial, false);
    assert(dialog.Settings() == initial);
    auto* format = dialog.findChild<QComboBox*>("exportFormat");
    auto* transparent = dialog.findChild<QCheckBox*>("exportTransparent");
    auto* scope = dialog.findChild<QComboBox*>("exportScope");
    format->setCurrentIndex(format->findData(static_cast<int>(ExportFormat::Jpeg)));
    assert(!transparent->isEnabled());
    auto* model = qobject_cast<QStandardItemModel*>(scope->model());
    assert(!model->item(scope->findData(static_cast<int>(LayerExportScope::Selected)))->isEnabled());
    dialog.findChild<QRadioButton*>("exportWhole")->setChecked(true);
    assert(!scope->isEnabled() && !dialog.Settings().per_layer);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    RegisterQtRasterCodec();
    TestTransparentWholeImage();
    TestPlanScopesAndNames();
    TestLayerFileIsTheLayerAlone();
    TestLayersRecomposeTheImage();
    TestFilesOnDisk();
    TestSettingsRoundTrip();
    TestDialog();
    std::cout << "ExportUi: todos os testes passaram." << std::endl;
    return 0;
}
