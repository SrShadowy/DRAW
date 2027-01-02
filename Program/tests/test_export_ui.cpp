// F42a/F42b — exportar com fundo transparente e camada por camada. A transparência é o compositor
// sem o papel; cada arquivo de camada é a camada sozinha como aparece (opacidade e máscara); a pilha
// dos arquivos recompõe a imagem; nada do documento muda; a escolha do diálogo é lembrada.

#include "canvas_pixel_hash.hpp"
#include "core/canvas/canvas.hpp"
#include "core/canvas/canvas_snapshot.hpp"
#include "event_wait.hpp"
#include "io/export_job.hpp"
#include "io/image_exporter.hpp"
#include "io/image_scale.hpp"
#include "io/layer_export.hpp"
#include "io/psd_reader.hpp"
#include "io/user_settings_io.hpp"
#include "ui/dialogs/export_dialog.hpp"
#include "ui/qt_bridge/qt_raster_codec.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <cmath>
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

ExportJob LayersJob(const Doc& doc, const std::string& folder) {
    ExportJob job;
    job.settings = {ExportFormat::Png, true, true, LayerExportScope::All};
    job.width = kW;
    job.height = kH;
    job.folder = folder;
    job.layers = PlanLayerExport(doc.canvas, LayerExportScope::All, {});
    return job;
}

QStringList FilesIn(const QString& folder) {
    return QDir(folder).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}

void TestFilesOnDisk() {
    std::cout << "[5] Um PNG por camada na pasta, com prefixo; pasta inexistente falha sem parar\n";
    Doc doc;
    QTemporaryDir dir;
    assert(dir.isValid());
    const std::string folder = dir.path().toStdString();
    ExportJob job = LayersJob(doc, folder);
    job.name = "desenho";
    ExportControl control;
    const ExportOutcome result = RunExportJob(doc.canvas, job, control);
    assert(result.written == 3 && result.failed.empty() && !result.cancelled && control.done == 3);
    assert(FilesIn(dir.path()) == QStringList({"desenho_Fundo.png", "desenho_Grupo - Tinta.png", "desenho_Topo.png"}));
    RasterImageBuffer read;
    assert(DecodeRasterImageFile(folder + "/desenho_Grupo - Tinta.png", read));
    assert(read.rgba8888 == RenderLayerToRgba(doc.canvas, doc.ink->Id(), false).rgba8888);

    ExportControl missing_control;
    const ExportOutcome missing = RunExportJob(doc.canvas, LayersJob(doc, folder + "/nao/existe"), missing_control);
    assert(missing.written == 0 && missing.failed.size() == 3 && missing_control.done == 3);

    ExportControl stopped;
    stopped.cancel = true;
    QTemporaryDir empty;
    const ExportOutcome none = RunExportJob(doc.canvas, LayersJob(doc, empty.path().toStdString()), stopped);
    assert(none.cancelled && none.written == 0 && none.failed.empty() && FilesIn(empty.path()).isEmpty());
}

void TestScaledFile() {
    std::cout << "[6] Tamanho e DPI no arquivo; a cor não vaza para a borda transparente; PSD leva as camadas\n";
    Doc doc;
    QTemporaryDir dir;
    ExportJob job;
    job.settings.transparent = true;
    job.width = kW / 2;
    job.height = kH / 2;
    job.dpi = 150;
    job.folder = dir.path().toStdString();
    job.name = "metade";
    ExportControl control;
    assert(RunExportJob(doc.canvas, job, control).written == 1);
    const QImage half(dir.path() + "/metade.png");
    assert(half.size() == QSize(kW / 2, kH / 2));
    assert(std::lround(half.dotsPerMeterX() * 0.0254) == 150);
    assert(half.pixelColor(2, 2) == QColor(30, 60, 200, 255));
    assert(qAlpha(half.pixel(45, 30)) == 0);

    // Disco de uma cor só sobre transparente, ampliado e reduzido: a cor continua a mesma na borda.
    RasterImageBuffer disc;
    disc.width = kW;
    disc.height = kH;
    disc.rgba8888.assign(static_cast<size_t>(kW) * kH * kChannels, 0);
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if ((x - 40) * (x - 40) + (y - 30) * (y - 30) < 400) {
                const uint8_t rgba[] = {200, 100, 50, 255};
                std::copy_n(rgba, kChannels, &disc.rgba8888[At(x, y)]);
            }
        }
    }
    constexpr int kFaintAlpha = 8;   // abaixo disso o arredondamento do alfa muda a cor
    for (const auto& [w, h] : {std::pair{37, 25}, std::pair{250, 170}}) {
        const RasterImageBuffer scaled = ScaleRgba(disc, w, h);
        assert(scaled.width == w && scaled.height == h);
        int opaque = 0;
        for (size_t i = 0; i < scaled.rgba8888.size(); i += kChannels) {
            const uint8_t* p = &scaled.rgba8888[i];
            opaque += p[kAlpha] == 255;
            if (p[kAlpha] >= kFaintAlpha) {
                assert(std::abs(p[0] - 200) <= 1 && std::abs(p[1] - 100) <= 1 && std::abs(p[2] - 50) <= 1);
            }
        }
        assert(opaque > 0);
    }
    assert(ScaleRgba(disc, kW, kH).rgba8888 == disc.rgba8888);

    job.settings.format = ExportFormat::Psd;
    ExportControl psd_control;
    assert(RunExportJob(doc.canvas, job, psd_control).written == 1);
    Canvas reopened(1, 1, 300.0);
    assert(IsOk(PsdReader::LoadFromFile(job.folder + "/metade.psd", reopened)));
    assert(reopened.Width() == kW && reopened.LayerCount() == doc.canvas.LayerCount());
}

void TestSettingsRoundTrip() {
    std::cout << "[7] A escolha do diálogo volta do settings.bin; padrão não grava nada\n";
    QTemporaryDir dir;
    const std::string path = dir.path().toStdString() + "/settings.bin";
    UserSettings settings;
    settings.export_options = {ExportFormat::Png, true, true, LayerExportScope::Selected};
    settings.export_options.scale_percent = 150;
    settings.export_options.jpeg_quality = 80;
    settings.export_options.folder = "/tmp/Saída";
    settings.export_options.pdf_page = PdfPageSize::A3;
    settings.export_options.pdf_margin_mm = 12;
    settings.export_options.psd_sixteen_bits = true;
    settings.sheet_guides.rulers = !settings.sheet_guides.rulers;   // o apêndice logo antes do da página
    settings.recent_brushes.paths = {"pincel"};   // o apêndice logo antes do da pasta
    settings.input.pressure_curve = {{0, 0}, {0.3, 0.6}, {1, 1}};   // o apêndice anterior presente
    assert(UserSettingsIO::Save(path, settings));
    UserSettings loaded;
    assert(UserSettingsIO::Load(path, loaded));
    assert(loaded.export_options == settings.export_options);
    assert(loaded.recent_brushes == settings.recent_brushes);
    assert(loaded.sheet_guides == settings.sheet_guides);
    UserSettings plain;
    assert(UserSettingsIO::Save(path, plain));
    UserSettings plain_loaded;
    plain_loaded.export_options.per_layer = true;
    assert(UserSettingsIO::Load(path, plain_loaded));
    assert(plain_loaded.export_options == ExportSettings{});
}

ExportDialog::Source SourceOf(const Doc& doc, const QString& folder) {
    ExportDialog::Source source;
    source.document = ShareCanvasSnapshot(doc.canvas);
    source.name = "desenho";
    source.folder = folder;
    source.thumbnail = QImage(kW, kH, QImage::Format_ARGB32_Premultiplied);
    source.thumbnail.fill(Qt::transparent);
    return source;
}

void TestDialog() {
    std::cout << "[8] Diálogo: começa na última escolha; cada formato liga só o que usa; tamanho proporcional\n";
    Doc doc;
    QTemporaryDir dir;
    ExportSettings initial{ExportFormat::Png, true, true, LayerExportScope::All};
    initial.scale_percent = 50;
    initial.folder = dir.path().toStdString();
    ExportDialog dialog(initial, SourceOf(doc, dir.path()));
    assert(dialog.Settings() == initial);
    auto* format = dialog.findChild<QComboBox*>("exportFormat");
    auto* scope = dialog.findChild<QComboBox*>("exportScope");
    auto* width = dialog.findChild<QSpinBox*>("exportWidth");
    auto* height = dialog.findChild<QSpinBox*>("exportHeight");
    auto* files = dialog.findChild<QLabel*>("exportFiles");
    auto* start = dialog.findChild<QPushButton*>("exportStart");
    const auto choose = [format](ExportFormat f) { format->setCurrentIndex(format->findData(static_cast<int>(f))); };
    assert(files->text().startsWith("Vai gravar 3 arquivos: desenho_Fundo.png"));
    assert(width->value() == kW / 2 && height->value() == kH / 2);
    width->setValue(kW * 2);
    assert(height->value() == kH * 2 && dialog.findChild<QSpinBox*>("exportScale")->value() == 200);
    assert(dialog.Job().width == kW * 2 && dialog.Job().height == kH * 2);

    choose(ExportFormat::Jpeg);
    assert(dialog.findChild<QCheckBox*>("exportTransparent")->isHidden());
    assert(!dialog.findChild<QSpinBox*>("exportQuality")->isHidden());
    choose(ExportFormat::Psd);
    assert(width->isHidden() && scope->isHidden() && !dialog.Job().settings.per_layer);
    assert(dialog.Job().width == kW && files->text() == "Vai gravar: desenho.psd");
    auto* depth = dialog.findChild<QComboBox*>("exportDepth");
    auto* page = dialog.findChild<QComboBox*>("exportPage");
    auto* dpi = dialog.findChild<QSpinBox*>("exportDpi");
    assert(!depth->isHidden() && page->isHidden());
    choose(ExportFormat::Psb);
    depth->setCurrentIndex(depth->findData(true));
    assert(dialog.Job().settings.psd_sixteen_bits && files->text() == "Vai gravar: desenho.psb");
    choose(ExportFormat::Pdf);   // um arquivo só, com uma página por camada
    assert(depth->isHidden() && !page->isHidden() && !dpi->isHidden() && !width->isHidden());
    assert(files->text().startsWith("Vai gravar: desenho.pdf (3 páginas") && ExportJobSteps(dialog.Job()) == 3);
    page->setCurrentIndex(page->findData(static_cast<int>(PdfPageSize::A4)));
    dialog.findChild<QSpinBox*>("exportMargin")->setValue(10);
    assert(dpi->isHidden() && dialog.Settings().pdf_page == PdfPageSize::A4 && dialog.Settings().pdf_margin_mm == 10);
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!shots.isEmpty()) {
        dialog.show();
        QApplication::processEvents();
        dialog.grab().save(shots + "/export_pdf.png");
        dialog.hide();
    }
    choose(ExportFormat::Png);
    auto* model = qobject_cast<QStandardItemModel*>(scope->model());
    assert(!model->item(scope->findData(static_cast<int>(LayerExportScope::Selected)))->isEnabled());
    dialog.findChild<QRadioButton*>("exportWhole")->setChecked(true);
    assert(scope->isHidden() && !dialog.Settings().per_layer);

    auto* name = dialog.findChild<QLineEdit*>("exportName");
    name->setText("capa.PNG");
    assert(files->text() == "Vai gravar: capa.png");
    name->clear();
    assert(!start->isEnabled());
    name->setText("capa");
    dialog.findChild<QLineEdit*>("exportFolder")->setText(dir.path() + "/nada");
    assert(!start->isEnabled());
}

void TestDialogExports() {
    std::cout << "[9] Exportar pelo diálogo: em segundo plano, com o documento de quando ele abriu\n";
    constexpr int kWaitMs = 20000;
    Doc doc;
    QTemporaryDir dir;
    const RasterImageBuffer expected = ImageExporter::RenderToRgba(doc.canvas, true);
    ExportDialog dialog(ExportSettings{}, SourceOf(doc, dir.path()));
    FillRect(doc.back->Grid(), 0, 0, kW, kH, Color32(1, 2, 3, 255));   // alguém pinta com o diálogo aberto
    auto* result = dialog.findChild<QLabel*>("exportResult");
    dialog.show();
    if (qEnvironmentVariableIsSet("DRAW_EXPORT_UI_SNAPSHOT")) {
        dialog.grab().save(qEnvironmentVariable("DRAW_EXPORT_UI_SNAPSHOT"));
    }
    dialog.StartExport();
    assert(dialog.IsExporting() && dialog.HasExported());
    dialog.StartExport();   // clique repetido não começa outra
    const bool finished = DrawTest::WaitFor([&]() { return !dialog.IsExporting(); }, kWaitMs);
    assert(finished && result->text().startsWith("1 arquivo exportado"));
    assert(dialog.isVisible() && FilesIn(dir.path()) == QStringList({"desenho.png"}));
    RasterImageBuffer read;
    assert(DecodeRasterImageFile(dir.path().toStdString() + "/desenho.png", read));
    assert(read.rgba8888 == expected.rgba8888);

    // Fechar no meio só cancela; o diálogo fica para dizer o que houve, e o segundo pedido fecha.
    dialog.findChild<QLineEdit*>("exportName")->setText("outro");
    assert(result->isHidden());   // mudou a escolha: o resultado de antes sai da tela
    dialog.StartExport();
    dialog.reject();
    assert(dialog.isVisible());
    const bool stopped = DrawTest::WaitFor([&]() { return !dialog.IsExporting(); }, kWaitMs);
    const bool wrote = FilesIn(dir.path()).contains("outro.png");   // pode já ter passado do ponto
    assert(stopped && result->text().startsWith(wrote ? "1 arquivo" : "Exportação cancelada"));
    dialog.reject();
    assert(!dialog.isVisible());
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
    TestScaledFile();
    TestSettingsRoundTrip();
    TestDialog();
    TestDialogExports();
    std::cout << "ExportUi: todos os testes passaram." << std::endl;
    return 0;
}
