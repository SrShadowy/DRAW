#include "../src/io/file_manager.hpp"
#include "../src/io/kra_reader.hpp"
#include "../src/io/sample16.hpp"
#include "../src/render/renderer.hpp"
#include "kra_fixture.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;
using namespace KraFixture;

namespace {

struct Opened {
    Status status = Status::Success;
    Canvas canvas;
    DrawLoadReport report;
};

Opened Open(const Bytes& bytes) {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "draw_test_case.kra";
    WriteBytes(path, bytes);
    Opened o;
    o.status = KraReader::LoadFromFile(path.string(), o.canvas, &o.report);
    std::filesystem::remove(path);
    return o;
}

const std::string kPaint = "<layer name=\"Tinta\" nodetype=\"paintlayer\" filename=\"layer1\" x=\"0\" y=\"0\" ";

using Lines = std::vector<std::string>;

// Perfil ICC só com a curva: gama 1,0 (luz linear, o padrão do Krita em 16 bits) ou outra.
Bytes IccWithGamma(uint16_t gamma_u8_8) {
    Bytes icc(128, 0);
    const auto u32 = [&icc](uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            icc.push_back(static_cast<uint8_t>(v >> shift));
        }
    };
    u32(1);
    for (const char c : std::string("rTRC")) {
        icc.push_back(static_cast<uint8_t>(c));
    }
    u32(144);
    u32(14);
    for (const char c : std::string("curv")) {
        icc.push_back(static_cast<uint8_t>(c));
    }
    u32(0);
    u32(1);
    icc.push_back(static_cast<uint8_t>(gamma_u8_8 >> 8));
    icc.push_back(static_cast<uint8_t>(gamma_u8_8 & 0xFF));
    return icc;
}

void TestSixteenBitsAndLinearLight() {
    std::cout << "[2] 16 bits, com o perfil comum e em luz linear..." << std::endl;
    for (int v = 0; v <= 65535; ++v) {
        const uint8_t exact = static_cast<uint8_t>(std::lround(v * 255.0 / 65535.0));
        assert(Sample16To8(static_cast<uint16_t>(v)) == exact);
    }
    // 0x8BB3 linear é o cinza 195 do sRGB; sem perfil linear, 139.
    const Bytes grey = {0xB3, 0x8B, 0xB3, 0x8B, 0xB3, 0x8B, 0xFF, 0xFF};
    const std::string layer = kPaint + "colorspacename=\"RGBA16\"/>";
    const Opened plain = Open(Document(layer, {{"proj/layers/layer1", LzfTile(grey)},
                                               {"proj/layers/layer1.icc", IccWithGamma(0x0233)}}));
    assert(plain.canvas.GetLayer(0)->Grid().GetPixel(5, 5) == Color32(139, 139, 139, 255));
    const Opened linear = Open(Document(layer, {{"proj/layers/layer1", LzfTile(grey)},
                                                {"proj/layers/layer1.icc", IccWithGamma(0x0100)}}));
    assert(linear.canvas.GetLayer(0)->Grid().GetPixel(5, 5) == Color32(195, 195, 195, 255));
    assert(plain.report.damaged_items.empty() && linear.report.damaged_items.empty());
}

void TestDefaultPixelClipAndMask() {
    std::cout << "[3] cor de fundo, herdar alfa e máscara do Krita..." << std::endl;
    const Opened o = Open(Document(
        kPaint + "channelflags=\"1110\"><masks><mask name=\"M\" nodetype=\"transparencymask\" "
                 "filename=\"mask1\" x=\"0\" y=\"0\"/></masks></layer>",
        {{"proj/layers/layer1", RawTile({0, 0, 0, 0}, "-32,0")},
         {"proj/layers/layer1.defaultpixel", {30, 20, 10, 255}},
         {"proj/layers/mask1.pixelselection", LzfTile({255}, "-32,-32")},
         {"proj/layers/mask1.pixelselection.defaultpixel", {0}}}));
    assert(IsOk(o.status) && o.report.damaged_items.empty());
    const Layer& layer = *o.canvas.GetLayer(0);
    assert(layer.IsClippingGroup());
    assert(layer.Grid().GetPixel(40, 40) == Color32(10, 20, 30, 255));   // onde não há ladrilho
    assert(layer.Grid().GetPixel(5, 5).a == 0);                          // ladrilho transparente vence
    assert(layer.Grid().GetPixel(70, 5).a == 0 && layer.Grid().ActiveTileCount() == 1);   // só o canvas
    assert(layer.HasMask() && layer.MaskGrid().GetPixel(5, 5).a == 0 && layer.MaskGrid().GetPixel(40, 5).a == 255);
}

void TestDamageIsReported() {
    std::cout << "[4] o que não abre é avisado, com o nome..." << std::endl;
    Bytes cut = LzfTile({1, 2, 3, 255});
    cut.resize(cut.size() / 2);
    const std::string mask = "><masks><mask name=\"M\" nodetype=\"transparencymask\" filename=\"mask1\"/></masks></layer>";
    const Opened o = Open(Document(kPaint + mask, {{"proj/layers/layer1", cut}, {"proj/layers/mask1", cut}}));
    assert(IsOk(o.status) && o.canvas.LayerCount() == 1);
    assert((o.report.damaged_items == Lines{"Tinta (camada)", "Tinta (máscara)"}));
    assert(!o.canvas.GetLayer(0)->HasMask());
    assert((Open(Document(kPaint + "/>", {})).report.damaged_items == Lines{"Tinta (camada)"}));   // sem o arquivo

    const Opened cmyk = Open(Document(kPaint + "colorspacename=\"CMYK\"/>",
                                      {{"proj/layers/layer1", RawTile({1, 2, 3, 4, 255})}}));
    assert(cmyk.report.unsupported_items.size() == 1 && cmyk.report.damaged_items.empty());
    assert(cmyk.canvas.GetLayer(0)->Grid().ActiveTileCount() == 0);

    // Estilo de camada: só avisa se algum efeito estiver ligado.
    const auto styled = [](const char* effect) {
        return Open(Document(kPaint + "layerstyle=\"{1}\"/>", {{"proj/layers/layer1", RawTile({1, 2, 3, 255})},
                    {"proj/annotations/layerstyles.asl", ToBytes(std::string("8BSLenabbool") + effect)}}));
    };
    assert((styled("\1").report.unsupported_items == Lines{"Tinta (estilo de camada)"}));
    assert(styled("\2").report.unsupported_items.empty());
}

void TestHostileFiles() {
    std::cout << "[5] arquivos malformados não derrubam nem leem fora da memória..." << std::endl;
    const auto with_data = [](const std::string& data) {
        return Open(Document(kPaint + "/>", {{"proj/layers/layer1", ToBytes(data)}}));
    };
    // Lados cujo produto dá a volta em 64 bits, posição no limite do inteiro, contagem absurda.
    for (const char* data : {"VERSION 2\nTILEWIDTH 2147483647\nTILEHEIGHT 2147483647\nPIXELSIZE 4\nDATA 1\n0,0,LZF,1\n\1",
                             "VERSION 2\nTILEWIDTH 65536\nTILEHEIGHT 65536\nPIXELSIZE 4\nDATA 1\n0,0,LZF,1\n\1",
                             "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 4\nDATA 1\n2147483647,0,LZF,1\n\1",
                             "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 4\nDATA 2147483647\n0,0,LZF,0\n",
                             "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 4\nDATA 1\n0,0,LZF,2147483647\n\1", ""}) {
        const Opened o = with_data(data);
        assert(IsOk(o.status) && o.report.damaged_items.size() == 1);
    }
    std::string deep;
    for (int i = 0; i < 200000; ++i) {
        deep += "<layer nodetype=\"grouplayer\"><layers>";
    }
    (void)Open(Document(deep, {}));   // sem estourar a pilha
    assert(!IsOk(Open(Document("", {}, "width=\"2000000\" height=\"2000000\"")).status));   // canvas gigante

    // Cor padrão em folha grande: os ladrilhos iguais são um só (eram gigabytes). Em 100000 px a
    // imagem da tela é que não caberia: a camada abre sem ela, com aviso. Máscara não tem esse custo.
    const std::string no_tiles = "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 4\nDATA 0\n";
    const std::string no_mask_tiles = "VERSION 2\nTILEWIDTH 64\nTILEHEIGHT 64\nPIXELSIZE 1\nDATA 0\n";
    const auto filled = [&](const std::string& side) {
        return Open(Document(
            kPaint + "><masks><mask name=\"M\" nodetype=\"transparencymask\" filename=\"mask1\"/></masks></layer>",
            {{"proj/layers/layer1", ToBytes(no_tiles)},
             {"proj/layers/layer1.defaultpixel", {30, 20, 10, 255}},
             {"proj/layers/mask1", ToBytes(no_mask_tiles)},
             {"proj/layers/mask1.defaultpixel", {0}}},
            "width=\"" + side + "\" height=\"" + side + "\""));
    };
    const Opened large = filled("30000");
    const SparseGrid& sheet = large.canvas.GetLayer(0)->Grid();
    assert(IsOk(large.status) && large.report.damaged_items.empty());
    assert(sheet.GetPixel(29999, 29999) == Color32(10, 20, 30, 255));
    assert(sheet.SharedTile(SparseGrid::MakeKey(0, 0)) == sheet.SharedTile(SparseGrid::MakeKey(50, 90)));
    const Opened huge = filled("100000");
    assert(IsOk(huge.status) && (huge.report.damaged_items == Lines{"Tinta (camada)"}));
    assert(huge.canvas.GetLayer(0)->Grid().ActiveTileCount() == 0);
    assert(huge.canvas.GetLayer(0)->MaskGrid().GetPixel(99999, 99999).a == 255);

    // Nome com "../": o leitor nunca grava em disco nem sai do zip.
    const Opened up = Open(Document(
        "<layer name=\"Sobe\" nodetype=\"paintlayer\" filename=\"../../../etc/passwd\"/>",
        {{"../../fora", {1, 2, 3}}}));
    assert(IsOk(up.status) && (up.report.damaged_items == Lines{"Sobe (camada)"}));
}

// Modo que o DRAW não tem abre como Normal, com aviso; pasta isolada só avisa se tiver dentro um modo
// que faça diferença, e "passar através" nunca avisa (é como o DRAW mistura).
void TestBlendDifferencesAreReported() {
    std::cout << "[6] modos de mesclagem sem par e pastas isoladas..." << std::endl;
    const Files paint = {{"proj/layers/layer1", RawTile({1, 2, 3, 255})}};
    const auto mode = [&paint](const std::string& op) {
        return Open(Document(kPaint + "compositeop=\"" + op + "\"/>", paint));
    };
    assert(mode("linear_dodge").canvas.GetLayer(0)->Mode() == BlendMode::Luminosity);
    const Opened luminize = mode("luminize");   // só o brilho; abria como Adição
    assert(luminize.canvas.GetLayer(0)->Mode() == BlendMode::Luminance && luminize.report.changed_items.empty());
    const Opened behind = mode("behind");
    assert(behind.canvas.GetLayer(0)->Mode() == BlendMode::Normal);
    assert((behind.report.changed_items == Lines{"Tinta (modo Atrás, abriu como Normal)"}));

    const auto group = [&paint](const std::string& attributes, const std::string& inner_op) {
        return Open(Document("<layer name=\"G\" nodetype=\"grouplayer\" " + attributes + "><layers>" + kPaint +
                             "compositeop=\"" + inner_op + "\"/></layers></layer>", paint));
    };
    const Opened isolated = group("compositeop=\"normal\"", "multiply");
    assert(isolated.report.changed_items.empty() && isolated.canvas.GetLayer(1)->IsolatesContent());
    const Opened pass = group("compositeop=\"screen\" passthrough=\"1\"", "multiply");
    assert(pass.report.changed_items.empty() && !pass.canvas.GetLayer(1)->IsolatesContent());
    const Opened screen = group("compositeop=\"screen\"", "normal");
    assert(screen.report.changed_items.empty() && screen.canvas.GetLayer(1)->Mode() == BlendMode::Screen);
    assert((group("compositeop=\"behind\"", "normal").report.changed_items ==
            Lines{"G (modo Atrás, abriu como Normal)"}));
}

struct Sample {
    int32_t x, y;
    int rgb[3];
};

// A imagem composta confere com as cores que o Krita gravou.
void ExpectPixels(const Canvas& canvas, int32_t side, const std::vector<Sample>& samples) {
    constexpr int kTolerance = 1;
    assert(canvas.Width() == side && canvas.Height() == side);
    std::vector<uint8_t> pixels(static_cast<size_t>(side * side * 4));
    TileSurface target{pixels.data(), side * 4, side, side, false};
    Renderer renderer(1);
    renderer.CompositeRect(canvas, target, RectI(0, 0, side, side));
    for (const Sample& s : samples) {
        const uint8_t* px = &pixels[static_cast<size_t>((s.y * side + s.x) * 4)];
        for (int c = 0; c < 3; ++c) {
            assert(std::abs(px[c] - s.rgb[c]) <= kTolerance);
        }
    }
}

// Arquivo gravado pelo Krita 6.0.5, com máscara de transparência; os valores são os da imagem que ele
// mesmo compôs. O resto do teste monta os arquivos à mão e poderia repetir um engano do leitor.
void TestRealKritaFile() {
    std::cout << "[7] arquivo gravado pelo Krita..." << std::endl;
    Canvas canvas;
    DrawLoadReport report;
    const std::string path = std::string(DRAW_TEST_GOLDEN_DIR) + "/krita_real.kra";
    assert(IsOk(KraReader::LoadFromFile(path, canvas, &report)));
    assert(report.damaged_items.empty() && report.unsupported_items.empty());
    assert(report.changed_items.empty());

    ExpectPixels(canvas, 64, {{0, 0, {0, 255, 0}},
                              {10, 20, {51, 216, 143}},
                              {30, 5, {125, 168, 238}},
                              {45, 60, {230, 187, 240}},
                              {55, 33, {228, 42, 234}},
                              {63, 63, {253, 32, 119}}});
}

// "Herdar alfa" sobre várias camadas, duas vezes no mesmo grupo: no DRAW as de baixo viram uma pasta,
// a base do recorte. A primeira recortada multiplica duas camadas; a segunda cobre também uma terceira.
void TestInheritAlphaOverSeveralLayers() {
    std::cout << "[8] herdar alfa sobre várias camadas (arquivo do Krita)..." << std::endl;
    Canvas canvas;
    DrawLoadReport report;
    assert(IsOk(KraReader::LoadFromFile(std::string(DRAW_TEST_GOLDEN_DIR) + "/krita_clip.kra", canvas, &report)));
    assert(report.changed_items.empty() && report.unsupported_items.empty());
    int bases = 0;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer& layer = *canvas.GetLayer(i);
        bases += layer.Name() == "Base do recorte" ? 1 : 0;
        assert(layer.Name() != "Base do recorte" || !layer.IsolatesContent());
    }
    assert(bases == 2);
    ExpectPixels(canvas, 128, {{8, 8, {49, 91, 23}},
                               {24, 40, {50, 88, 49}},
                               {56, 24, {114, 103, 136}},
                               {72, 72, {165, 59, 129}},
                               {88, 120, {96, 141, 13}},
                               {104, 56, {64, 163, 110}},
                               {120, 8, {253, 224, 113}}});
}

// Uma faixa por modo, camadas translúcidas sobre fundo opaco: Saturação, Luminosidade do Krita, Cor mais
// escura e mais clara, Exclusão, Luz brilhante, Luz do pino, Mistura sólida, Subtrair e Dividir.
void TestKritaBlendModes() {
    std::cout << "[9] modos de mesclagem (arquivo do Krita)..." << std::endl;
    Canvas canvas;
    DrawLoadReport report;
    assert(IsOk(KraReader::LoadFromFile(std::string(DRAW_TEST_GOLDEN_DIR) + "/krita_modes.kra", canvas, &report)));
    assert(report.changed_items.empty() && canvas.LayerCount() == 11);
    ExpectPixels(canvas, 128, {{5, 24, {97, 111, 250}}, {5, 100, {94, 79, 33}},
                               {17, 31, {245, 111, 202}}, {17, 100, {167, 128, 40}},
                               {29, 38, {107, 54, 46}}, {29, 100, {248, 108, 17}},
                               {41, 45, {180, 91, 172}}, {41, 100, {194, 49, 136}},
                               {53, 52, {136, 88, 177}}, {53, 100, {35, 126, 248}},
                               {65, 59, {135, 110, 87}}, {65, 100, {202, 21, 42}},
                               {77, 26, {42, 201, 190}}, {77, 100, {86, 127, 43}},
                               {89, 33, {11, 240, 196}}, {89, 100, {211, 193, 57}},
                               {101, 40, {161, 22, 50}}, {101, 100, {119, 166, 116}},
                               {113, 47, {241, 240, 242}}, {113, 100, {252, 154, 197}}});
}

} // namespace

int main(int, char**) {
    const std::string maindoc =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<DOC xmlns=\"http://www.calligra.org/DTD/krita\">\n"
        " <IMAGE width=\"64\" height=\"64\" x-res=\"200\" y-res=\"200\" colorspacename=\"RGBA\" name=\"proj\">\n"
        "  <layers>\n"
        "   <layer name=\"Topo\" nodetype=\"paintlayer\" filename=\"layer2\" opacity=\"128\" visible=\"1\" "
        "alphalock=\"1\" compositeop=\"multiply\" x=\"2\" y=\"3\"/>\n"
        "   <layer name=\"Contorno\" nodetype=\"shapelayer\" filename=\"layer3\" opacity=\"255\" visible=\"1\"/>\n"
        "   <layer name=\"Pasta\" nodetype=\"grouplayer\" opacity=\"255\" visible=\"1\" collapsed=\"1\">\n"
        "    <layers>\n"
        "     <layer name=\"Base &amp; Cor\" nodetype=\"paintlayer\" filename=\"layer1\" opacity=\"255\" visible=\"1\" x=\"0\" y=\"0\">\n"
        "      <masks>\n"
        "       <mask name=\"Mascara\" nodetype=\"transparencymask\" filename=\"mask1\" x=\"0\" y=\"0\"/>\n"
        "       <mask name=\"Nitidez\" nodetype=\"filtermask\" filename=\"mask2\" x=\"0\" y=\"0\"/>\n"
        "      </masks>\n"
        "     </layer>\n"
        "    </layers>\n"
        "   </layer>\n"
        "  </layers>\n"
        " </IMAGE>\n"
        "</DOC>\n";

    const auto zip_bytes = BuildStoredZip({
        {"mimetype", ToBytes("application/x-krita")},
        {"maindoc.xml", ToBytes(maindoc)},
        {"proj/layers/layer1", RawTile({56, 34, 12, 255})},
        {"proj/layers/mask1", LzfTile({55})},
        {"proj/layers/layer2", LzfTile({100, 150, 200, 255})},
    });

    const std::filesystem::path kra_path = std::filesystem::temp_directory_path() / "draw_test.kra";
    WriteBytes(kra_path, zip_bytes);

    Canvas canvas;
    FileManager fm;
    DrawLoadReport report;
    assert(fm.OpenDocument(kra_path.string(), canvas, &report) == Status::Success);
    // F46c: o que ficou de fora é contado, com nome e tipo; o resto abre como antes.
    assert(report.unsupported_items.size() == 2 && report.damaged_items.empty());
    assert(report.unsupported_items[0] == "Nitidez (máscara de filtro)");
    assert(report.unsupported_items[1] == "Contorno (camada vetorial)");
    assert(canvas.Width() == 64);
    assert(canvas.Height() == 64);
    assert(canvas.DPI() == 200.0);
    assert(canvas.LayerCount() == 3); // Base & Cor (bottom), Pasta, Topo (top)

    const Layer* base = canvas.GetLayer(0);
    const Layer* folder = canvas.GetLayer(1);
    const Layer* top = canvas.GetLayer(2);
    assert(base && folder && top);
    assert(base->Name() == "Base & Cor");
    assert(folder->Type() == LayerType::Folder);
    assert(folder->IsCollapsed());
    assert(base->ParentFolderId() == folder->Id());
    assert(base->HasMask());
    assert(base->MaskGrid().GetPixel(0, 0).a == 200); // 255 - 55

    const Color32 bpx = base->Grid().GetPixel(0, 0);
    assert(bpx.r == 12 && bpx.g == 34 && bpx.b == 56 && bpx.a == 255);

    assert(top->Name() == "Topo");
    assert(top->Mode() == BlendMode::Multiply);
    assert(top->IsLockTransparency());
    const Color32 tpx = top->Grid().GetPixel(2, 3);
    assert(tpx.r == 200 && tpx.g == 150 && tpx.b == 100 && tpx.a == 255);

    std::filesystem::remove(kra_path);

    // Corrupted KRA fails cleanly
    const std::filesystem::path bad_kra = std::filesystem::temp_directory_path() / "draw_bad.kra";
    WriteBytes(bad_kra, {'P', 'K', 3, 4, 0});
    assert(KraReader::LoadFromFile(bad_kra.string(), canvas) != Status::Success);
    std::filesystem::remove(bad_kra);

    TestSixteenBitsAndLinearLight();
    TestDefaultPixelClipAndMask();
    TestDamageIsReported();
    TestHostileFiles();
    TestBlendDifferencesAreReported();
    TestRealKritaFile();
    TestInheritAlphaOverSeveralLayers();
    TestKritaBlendModes();
    return 0;
}
