// F42c — exportar PDF: a tabela de objetos aponta para o lugar certo, a imagem descomprimida é a do
// desenho sobre o papel, a página tem o tamanho pedido, uma página por camada e cancelar não deixa arquivo.
#include "../src/core/canvas/canvas.hpp"
#include "../src/io/export_job.hpp"
#include "../src/io/image_exporter.hpp"
#include "../src/io/pdf_page.hpp"
#include "../src/io/pdf_writer.hpp"

#include <atomic>
#include <cassert>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>
#include <zlib.h>

using namespace Draw;

namespace {

constexpr int kW = 90;
constexpr int kH = 60;
constexpr double kPointTolerance = 0.01;

std::string ReadFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// O corpo do objeto `number`, achado pela tabela (e não procurando o texto).
std::string ObjectAt(const std::string& pdf, int number) {
    const size_t start_at = pdf.rfind("startxref\n");
    assert(start_at != std::string::npos);
    const size_t table = std::stoull(pdf.substr(start_at + 10));
    assert(pdf.compare(table, 5, "xref\n") == 0);
    const size_t first = pdf.find("0000000000 65535 f \n", table);
    constexpr size_t kEntryBytes = 20;
    const size_t offset = std::stoull(pdf.substr(first + kEntryBytes * static_cast<size_t>(number), 10));
    const std::string head = std::to_string(number) + " 0 obj\n";
    assert(pdf.compare(offset, head.size(), head) == 0);
    return pdf.substr(offset + head.size(), pdf.find("\nendobj\n", offset) - offset - head.size());
}

// "chave 12" ou "chave 12 0 R" -> 12.
int IntAfter(const std::string& text, const std::string& key) {
    const size_t at = text.find(key);
    assert(at != std::string::npos);
    return std::stoi(text.substr(at + key.size()));
}

std::vector<double> NumbersAfter(const std::string& text, const std::string& key, int count) {
    const size_t at = text.find(key);
    assert(at != std::string::npos);
    const char* next = text.c_str() + at + key.size();
    std::vector<double> out;
    for (int i = 0; i < count; ++i) {
        char* end = nullptr;
        out.push_back(std::strtod(next, &end));
        assert(end != next);
        next = end;
    }
    return out;
}

// As páginas, na ordem.
std::vector<std::string> Pages(const std::string& pdf) {
    const std::string tree = ObjectAt(pdf, 2);
    const int count = IntAfter(tree, "/Count ");
    std::vector<std::string> pages;
    size_t at = tree.find("/Kids [") + 7;
    for (int i = 0; i < count; ++i) {
        pages.push_back(ObjectAt(pdf, std::stoi(tree.substr(at))));
        at = tree.find("R ", at) + 2;
    }
    return pages;
}

// Os pixels RGB da imagem da página, desfazendo o zlib e os filtros de linha.
std::vector<uint8_t> PagePixels(const std::string& pdf, const std::string& page, int width, int height) {
    const int number = IntAfter(page, "/Im0 ");
    const std::string tail = ObjectAt(pdf, IntAfter(ObjectAt(pdf, number), "/Length "));
    const size_t stored = std::stoull(tail);
    const size_t head = pdf.find("\n" + std::to_string(number) + " 0 obj\n");
    const size_t data = pdf.find("stream\n", head) + 7;
    assert(pdf.compare(data + stored, 10, "\nendstream") == 0);
    assert(IntAfter(ObjectAt(pdf, number), "/Width ") == width && IntAfter(ObjectAt(pdf, number), "/Height ") == height);

    const size_t row_bytes = static_cast<size_t>(width) * 3;
    std::vector<uint8_t> raw((row_bytes + 1) * static_cast<size_t>(height));
    uLongf made = static_cast<uLongf>(raw.size());
    assert(uncompress(raw.data(), &made, reinterpret_cast<const Bytef*>(pdf.data() + data), static_cast<uLong>(stored)) == Z_OK);
    assert(made == raw.size());
    std::vector<uint8_t> pixels(row_bytes * static_cast<size_t>(height));
    for (size_t y = 0; y < static_cast<size_t>(height); ++y) {
        const uint8_t* row = raw.data() + y * (row_bytes + 1);
        assert(row[0] <= 2);
        for (size_t i = 0; i < row_bytes; ++i) {
            const uint8_t left = i >= 3 ? pixels[y * row_bytes + i - 3] : 0;
            const uint8_t up = y > 0 ? pixels[(y - 1) * row_bytes + i] : 0;
            const int predicted = row[0] == 1 ? left : (row[0] == 2 ? up : 0);
            pixels[y * row_bytes + i] = static_cast<uint8_t>(row[i + 1] + predicted);
        }
    }
    return pixels;
}

void AssertSamePixels(const std::vector<uint8_t>& rgb, const RasterImageBuffer& image) {
    assert(rgb.size() / 3 == image.rgba8888.size() / 4);
    for (size_t i = 0; i < rgb.size() / 3; ++i) {
        assert(image.rgba8888[i * 4 + 3] == 255);   // com papel opaco nada é transparente
        for (size_t c = 0; c < 3; ++c) {
            assert(rgb[i * 3 + c] == image.rgba8888[i * 4 + c]);
        }
    }
}

Canvas BuildDocument() {
    Canvas canvas(kW, kH, 150);
    canvas.SetPaperColor(Color32(250, 240, 220, 255));
    for (int y = 5; y < 40; ++y) {
        for (int x = 5; x < 70; ++x) {
            canvas.GetLayer(0)->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x * 3), static_cast<uint8_t>(y * 5), 90,
                                                               static_cast<uint8_t>(100 + x)));
        }
    }
    LayerPtr top = canvas.AddLayer("Topo");
    for (int x = 0; x < kW; ++x) {
        top->Grid().SetPixel(x, 50, Color32(200, 20, 20, 255));
    }
    return canvas;
}

ExportJob PdfJob(const std::filesystem::path& folder, const char* name) {
    ExportJob job;
    job.settings.format = ExportFormat::Pdf;
    job.width = kW;
    job.height = kH;
    job.dpi = 150;
    job.folder = folder.string();
    job.name = name;
    return job;
}

void TestPagePlacement() {
    // 90 x 60 px a 150 DPI: 43,2 x 28,8 pontos; 10 mm de margem = 28,346 pontos de cada lado.
    const PdfPageLayout own = PlacePdfImage(PdfPageSize::Drawing, 10, kW, kH, 150);
    assert(std::abs(own.width - 43.2) < kPointTolerance && std::abs(own.height - 28.8) < kPointTolerance);
    assert(std::abs(own.x - 28.346) < kPointTolerance && std::abs(own.page_width - 99.893) < kPointTolerance);

    // Deitado: a folha A4 deita junto (841,89 x 595,28) e o desenho encosta na margem de um dos lados.
    const PdfPageLayout a4 = PlacePdfImage(PdfPageSize::A4, 10, kW, kH, 150);
    assert(std::abs(a4.page_width - 841.89) < kPointTolerance && std::abs(a4.page_height - 595.276) < kPointTolerance);
    assert(std::abs(a4.width / a4.height - 1.5) < kPointTolerance && a4.x >= 28.34 && a4.y >= 28.34);
    assert(std::min(a4.x, a4.y) < 28.36);
    const PdfPageLayout standing = PlacePdfImage(PdfPageSize::A4, 0, kH, kW, 150);
    assert(standing.page_width < standing.page_height);

    // 30000 px a 72 DPI passam das 200 polegadas: a unidade cresce e a página continua do tamanho certo.
    const PdfPageLayout big = PlacePdfImage(PdfPageSize::Drawing, 0, 30000, 100, 72);
    assert(big.user_unit == 3 && big.page_width <= 14400);
    assert(std::abs(big.page_width * big.user_unit - 30000) < kPointTolerance);
    std::cout << "Teste 1: tamanho da página, margem, folha deitada e página gigante. OK" << std::endl;
}

void TestWholeImage(const std::filesystem::path& folder) {
    const Canvas canvas = BuildDocument();
    const ExportJob job = PdfJob(folder, "Coração");
    assert(ExportJobPaths(job).size() == 1);
    ExportControl control;
    // Com o idioma do sistema em português a vírgula não pode entrar nos números.
    const char* changed = std::setlocale(LC_NUMERIC, "pt_BR.UTF-8");
    const ExportOutcome outcome = RunExportJob(canvas, job, control);
    std::setlocale(LC_NUMERIC, "C");
    assert(outcome.written == 1 && control.done == 1);
    const std::string pdf = ReadFile(std::filesystem::path(ExportJobPaths(job).front()));
    assert(pdf.compare(0, 9, "%PDF-1.6\n") == 0 && pdf.ends_with("%%EOF\n"));
    assert(ObjectAt(pdf, 1).find("/Type /Catalog") != std::string::npos);
    const auto pages = Pages(pdf);
    assert(pages.size() == 1);
    const auto box = NumbersAfter(pages[0], "/MediaBox [", 4);
    assert(std::abs(box[2] - 43.2) < kPointTolerance && std::abs(box[3] - 28.8) < kPointTolerance);
    assert(pdf.find("/Title <FEFF0043006F0072006100E700E3006F>") != std::string::npos);
    AssertSamePixels(PagePixels(pdf, pages[0], kW, kH), ImageExporter::RenderToRgba(canvas, true));
    std::cout << "Teste 2: pixels iguais aos do desenho" << (changed ? ", com vírgula no idioma do sistema" : "") << ". OK"
              << std::endl;
}

void TestPagePerLayerAndCancel(const std::filesystem::path& folder) {
    const Canvas canvas = BuildDocument();
    ExportJob job = PdfJob(folder, "camadas");
    job.settings.per_layer = true;
    assert(ExportJobPaths(job).empty());   // nenhuma camada: nada a gravar
    job.layers = PlanLayerExport(canvas, LayerExportScope::All, {});
    assert(ExportJobPaths(job).size() == 1 && ExportJobSteps(job) == 2);
    ExportControl control;
    assert(RunExportJob(canvas, job, control).written == 1 && control.done == 2);
    const std::filesystem::path path = ExportJobPaths(job).front();
    const std::string pdf = ReadFile(path);
    const auto pages = Pages(pdf);
    assert(pages.size() == 2);
    for (size_t i = 0; i < pages.size(); ++i) {
        AssertSamePixels(PagePixels(pdf, pages[i], kW, kH), RenderLayerToRgba(canvas, job.layers[i].layer_id, true));
    }

    // Cancelado no meio: o arquivo que já existia fica como estava e não sobra temporário.
    std::ostringstream sink;
    PdfWriter writer(sink);
    std::atomic<bool> cancel{true};
    assert(!writer.AddImagePage(ImageExporter::RenderToRgba(canvas), {}, &cancel));
    const auto files_before = std::distance(std::filesystem::directory_iterator(folder), {});
    ExportControl stopped;
    stopped.cancel = true;
    assert(RunExportJob(canvas, job, stopped).cancelled);
    assert(ReadFile(path) == pdf);
    assert(std::distance(std::filesystem::directory_iterator(folder), {}) == files_before);
    std::cout << "Teste 3: uma página por camada; cancelar não mexe no que existia. OK" << std::endl;
}

} // namespace

int main(int, char**) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "draw_test_pdf_writer";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    TestPagePlacement();
    TestWholeImage(folder);
    TestPagePerLayerAndCancel(folder);
    std::filesystem::remove_all(folder);
    std::cout << "PdfWriter: todos os testes passaram." << std::endl;
    return 0;
}
