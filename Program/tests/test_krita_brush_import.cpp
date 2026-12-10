// SPEC-006 — importar do GIMP/Krita: .gbr, .gih (1º quadro) e .kpp (PNG + XML do preset, ponta
// embutida em base64, ponta paramétrica, formato antigo com a ponta ao lado do arquivo).
#include "../src/brush/brush_tip.hpp"
#include "../src/ui/brush/brush_import.hpp"
#include "../src/ui/brush/kpp_brush_import.hpp"
#include "gbr_test_builder.hpp"
#include "zip_test_builder.hpp"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImageWriter>
#include <QTemporaryDir>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;
using namespace GbrTest;

namespace {

QString WriteBytes(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    assert(file.open(QIODevice::WriteOnly));
    file.write(bytes);
    file.close();
    return path;
}

QByteArray ToQBytes(const std::vector<uint8_t>& bytes) {
    return QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size()));
}

// .kpp = PNG (miniatura) com os textos "version" e "preset", como o Krita grava.
QByteArray BuildKpp(const QString& preset_xml) {
    QImage thumb(8, 8, QImage::Format_RGB32);
    thumb.fill(Qt::gray);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "png");
    writer.setText("version", "5.0");
    writer.setText("preset", preset_xml);
    assert(writer.write(thumb));
    return buffer.data();
}

QString PresetXml(const QString& name, const QString& brush_definition, const QString& resources) {
    return QString("<Preset paintopid=\"paintbrush\" name=\"%1\" embedded_resources=\"1\">%2"
                   "<param name=\"brush_definition\" type=\"string\"><![CDATA[%3]]></param>"
                   "<param name=\"paintop\" type=\"string\"><![CDATA[paintbrush]]></param></Preset>")
        .arg(name, resources, brush_definition);
}

void TestGbrAndGih() {
    std::cout << "[1] .gbr: nome/espaçamento/ponta; .gih: 1º quadro + quadros extras contados..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const GbrSpec tip = GrayGbr(14, 9, 1, "Carv\xC3\xA3o");
    const QString gbr = WriteBytes(tmp.filePath("carvao.gbr"), ToQBytes(BuildGbr(tip)));
    BrushImportReport r = ImportBrushFile(gbr, tmp.filePath("tips"));
    assert(r.ok && r.presets.size() == 1);
    assert(r.presets[0].tip_frame_paths.empty() && r.presets[0].params.tip_frames.empty());
    assert(r.presets[0].name == "Carv\xC3\xA3o");
    assert(r.presets[0].params.spacing == 0.2);
    assert(r.presets[0].params.size == 14.0);
    assert(r.presets[0].params.custom_tip && r.presets[0].params.custom_tip->Mask() == tip.pixels);

    const std::vector<GbrSpec> frames = {GrayGbr(6, 6, 2, "f1"), GrayGbr(6, 6, 3, "f2"), GrayGbr(6, 6, 4, "f3")};
    const QString gih = WriteBytes(tmp.filePath("folhas.gih"), ToQBytes(BuildGih("Folhas", frames)));
    r = ImportBrushFile(gih, tmp.filePath("tips"));
    assert(r.ok && r.presets.size() == 1);
    assert(r.presets[0].name == "Folhas");
    assert(r.presets[0].params.custom_tip->Mask() == frames[0].pixels);
    // F17: todos os quadros viram a ponta animada, um PNG por quadro.
    const BrushPreset& pipe = r.presets[0];
    assert(pipe.tip_frame_paths.size() == 3 && pipe.params.tip_frames.size() == 3);
    assert(pipe.tip_frame_paths[0] == pipe.tip_image_path);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        assert(QFile::exists(QString::fromStdString(pipe.tip_frame_paths[i])));
        assert(pipe.params.tip_frames[i]->Mask() == frames[i].pixels);
    }
}

void TestRgbaGbr() {
    std::cout << "[2] .gbr RGBA branco sobre transparente: a ponta é o alfa..." << std::endl;
    QTemporaryDir tmp;
    GbrSpec rgba;
    rgba.width = 4;
    rgba.height = 2;
    rgba.bytes = 4;
    std::vector<uint8_t> alpha = {0, 40, 80, 120, 160, 200, 240, 255};
    for (uint8_t a : alpha) {
        rgba.pixels.insert(rgba.pixels.end(), {255, 255, 255, a});
    }
    const QString path = WriteBytes(tmp.filePath("rgba.gbr"), ToQBytes(BuildGbr(rgba)));
    const BrushImportReport r = ImportBrushFile(path, tmp.filePath("tips"));
    assert(r.ok && r.presets[0].params.custom_tip->Mask() == alpha);
}

void TestKppEmbeddedTip() {
    std::cout << "[3] .kpp do Krita 5: ponta .gbr embutida, nome, espaçamento e escala..." << std::endl;
    QTemporaryDir tmp;
    const GbrSpec tip = GrayGbr(10, 7, 5, "interna");
    const QString b64 = QString::fromLatin1(ToQBytes(BuildGbr(tip)).toBase64());
    const QString resources = QString("<resources><resource type=\"brushes\" md5sum=\"abc\" name=\"interna\" "
                                      "filename=\"interna.gbr\"><![CDATA[%1]]></resource></resources>")
                                  .arg(b64);
    const QString brush = "<Brush type=\"gbr_brush\" BrushVersion=\"2\" filename=\"interna.gbr\" "
                          "md5sum=\"abc\" spacing=\"0.15\" scale=\"2\" angle=\"0\"/>";
    const QString kpp = WriteBytes(tmp.filePath("lapis.kpp"),
                                   BuildKpp(PresetXml(QString::fromUtf8("Lápis Krita"), brush, resources)));
    const BrushImportReport r = ImportBrushFile(kpp, tmp.filePath("tips"));
    assert(r.ok && r.presets.size() == 1 && r.error.isEmpty());
    const BrushPreset& p = r.presets[0];
    assert(QString::fromStdString(p.name) == QString::fromUtf8("Lápis Krita"));
    assert(p.params.spacing == 0.15);
    assert(p.params.size == 20.0);   // maior lado (10) × escala (2)
    assert(p.params.custom_tip && p.params.custom_tip->Mask() == tip.pixels);
}

void TestKppAutoBrush() {
    std::cout << "[4] .kpp com ponta paramétrica: diâmetro vira tamanho, sem PNG..." << std::endl;
    QTemporaryDir tmp;
    const QString brush = "<Brush type=\"auto_brush\" spacing=\"0.07\"><MaskGenerator diameter=\"42\" "
                          "ratio=\"1\" type=\"circle\" id=\"default\"/></Brush>";
    const QString kpp = WriteBytes(tmp.filePath("redondo.kpp"), BuildKpp(PresetXml("Redondo", brush, "")));
    const QString tips_dir = tmp.filePath("tips");
    const BrushImportReport r = ImportBrushFile(kpp, tips_dir);
    assert(r.ok && r.presets.size() == 1);
    assert(r.presets[0].name == "Redondo");
    assert(r.presets[0].params.size == 42.0 && r.presets[0].params.spacing == 0.07);
    assert(!r.presets[0].params.custom_tip && r.presets[0].tip_image_path.empty());
    assert(!QDir(tips_dir).exists());
}

void TestKppOldFormatAndRefusals() {
    std::cout << "[5] .kpp antigo: ponta ao lado do arquivo; sem ponta e não-kpp recusados..." << std::endl;
    QTemporaryDir tmp;
    const QString brush = "<Brush type=\"gbr_brush\" filename=\"fora.gbr\" spacing=\"0.3\" scale=\"1\"/>";
    const QString kpp = WriteBytes(tmp.filePath("antigo.kpp"), BuildKpp(PresetXml("Antigo", brush, "")));
    BrushImportReport r = ImportBrushFile(kpp, tmp.filePath("tips"));
    assert(!r.ok && r.error.contains("fora.gbr"));

    const GbrSpec tip = GrayGbr(5, 5, 6, "fora");
    WriteBytes(tmp.filePath("fora.gbr"), ToQBytes(BuildGbr(tip)));
    r = ImportBrushFile(kpp, tmp.filePath("tips"));
    assert(r.ok && r.presets[0].params.custom_tip->Mask() == tip.pixels);

    // PNG comum (sem o texto "preset") não é preset.
    QImage plain(4, 4, QImage::Format_RGB32);
    plain.fill(Qt::white);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    plain.save(&buffer, "PNG");
    ImportedTip out;
    QString error;
    assert(!ParseKppPreset(buffer.data(), {}, out, error) && error.contains("XML"));

    r = ImportBrushFile(WriteBytes(tmp.filePath("x.sut"), "SQLite format 3"), tmp.filePath("tips"));
    assert(!r.ok && r.error.contains(".sut"));
}

QString Param(const QString& name, const QString& value) {
    return QString("<param type=\"string\" name=\"%1\"><![CDATA[%2]]></param>").arg(name, value);
}

// Preset com parâmetros extras (dinâmicas) além do brush_definition.
QString PresetWithParams(const QString& paintop, const QString& brush, const QString& extra) {
    return QString("<Preset paintopid=\"%1\" name=\"Din\">"
                   "<param name=\"brush_definition\" type=\"string\"><![CDATA[%2]]></param>%3"
                   "<param name=\"paintop\" type=\"string\"><![CDATA[%1]]></param></Preset>")
        .arg(paintop, brush, extra);
}

void TestKritaDynamics() {
    std::cout << "[7] dinâmicas do Krita: spray e sensores fuzzy viram a variação de carimbo..." << std::endl;
    QTemporaryDir tmp;
    const QString round = "<Brush type=\"auto_brush\" spacing=\"0.1\"><MaskGenerator diameter=\"100\"/></Brush>";
    // Spray (como o Stamp Hearts real): área 500 px, 3 partículas, tamanho e opacidade aleatórios.
    const QString spray = Param("Spray/diameter", "500") + Param("Spray/scale", "1") +
                          Param("Spray/particleCount", "3") + Param("Spray/spacing", "0.3") +
                          Param("ShapeDynamics/enabled", "true") + Param("ShapeDynamics/randomSize", "true") +
                          Param("ColorOption/useRandomOpacity", "true");
    BrushImportReport r = ImportBrushFile(
        WriteBytes(tmp.filePath("spray.kpp"), BuildKpp(PresetWithParams("spraybrush", round, spray))),
        tmp.filePath("tips"));
    assert(r.ok);
    const BrushParams& s = r.presets[0].params;
    assert(s.scatter == 2.5 && s.dab_count == 3);
    assert(s.size_jitter == 1.0 && s.opacity_jitter == 1.0 && s.rotation_jitter_deg == 0.0);
    assert(std::fabs(s.spacing - 1.5) < 1e-12);   // 0,3 × 500 / 100: o espaçamento é da área

    // Pincel de pixels (como o Stamp Sparkles real): fuzzy 0,74..1 no tamanho; rotação desligada.
    const QString sensors =
        Param("PressureSize", "true") +
        Param("SizeSensor", "<!DOCTYPE params><params id=\"sensorslist\"><ChildSensor id=\"fuzzy\">"
                            "<curve>0,0.75;1,1;</curve></ChildSensor><ChildSensor id=\"pressure\"/></params>") +
        Param("PressureRotation", "false") +
        Param("RotationSensor", "<params id=\"fuzzy\"><curve>0,0;1,0.5;</curve></params>") +
        Param("PressureScatter", "true") + Param("ScatterValue", "0.74");
    r = ImportBrushFile(
        WriteBytes(tmp.filePath("pixel.kpp"), BuildKpp(PresetWithParams("paintbrush", round, sensors))),
        tmp.filePath("tips"));
    assert(r.ok);
    const BrushParams& p = r.presets[0].params;
    assert(p.size_jitter == 0.25 && p.rotation_jitter_deg == 0.0 && p.scatter == 0.74);
    assert(p.dab_count == 1 && p.opacity_jitter == 0.0 && p.spacing == 0.1);
}

void TestKritaSketch() {
    std::cout << "[8] motor sketch do Krita (como o Chrome Large real) vira o modo Sketch..." << std::endl;
    QTemporaryDir tmp;
    const QString round = "<Brush type=\"auto_brush\" spacing=\"0.1\"><MaskGenerator diameter=\"60\"/></Brush>";
    const QString sketch =
        Param("Sketch/lineWidth", "4") + Param("Sketch/offset", "10") + Param("Sketch/probability", "1") +
        Param("Sketch/magnetify", "true") + Param("Sketch/makeConnection", "true") +
        Param("Sketch/distanceOpacity", "true") + Param("PressureSize", "true") +
        Param("SizeSensor", "<params id=\"pressure\"><curve>0,0.5;1,1;</curve></params>") +
        Param("OpacitySensor", "<params id=\"pressure\"><curve>0,0;0.56,0.22;1,1;</curve></params>");
    const BrushImportReport r = ImportBrushFile(
        WriteBytes(tmp.filePath("chrome.kpp"), BuildKpp(PresetWithParams("sketchbrush", round, sketch))),
        tmp.filePath("tips"));
    assert(r.ok);
    const BrushParams& p = r.presets[0].params;
    assert(p.sketch && p.sketch_line_width == 4.0 && p.sketch_offset == 0.1 && p.sketch_density == 1.0);
    assert(p.sketch_magnetify && p.sketch_link_previous);
    assert(std::fabs(p.size - 60.0 / std::sqrt(2.0)) < 1e-9);   // distanceOpacity: raio ÷ √2
    assert(p.min_size_ratio == 0.5 && p.min_density_ratio == 0.0);
    // Sem sensor de pressão no tamanho: a pressão não mexe no tamanho.
    const BrushImportReport plain = ImportBrushFile(
        WriteBytes(tmp.filePath("plain.kpp"), BuildKpp(PresetWithParams("paintbrush", round, ""))),
        tmp.filePath("tips"));
    assert(plain.ok && plain.presets[0].params.min_size_ratio == 1.0 && !plain.presets[0].params.sketch);
}

void TestKritaTexture() {
    std::cout << "[9] textura de padrão do Krita (base64 duplo, escala, inverter, subtrair) e airbrush..." << std::endl;
    QTemporaryDir tmp;
    // Padrão 4×4: metade esquerda preta, direita branca.
    QImage pattern(4, 4, QImage::Format_RGB32);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) pattern.setPixel(x, y, x < 2 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
    }
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    pattern.save(&png, "PNG");
    const QString b64twice = QString::fromLatin1(png.data().toBase64().toBase64());
    const QString round = "<Brush type=\"auto_brush\" spacing=\"0.1\"><MaskGenerator diameter=\"40\"/></Brush>";
    const QString texture =
        Param("Texture/Pattern/Enabled", "true") +
        QString("<param type=\"bytearray\" name=\"Texture/Pattern/Pattern\">%1</param>").arg(b64twice) +
        Param("Texture/Pattern/Scale", "1") + Param("Texture/Pattern/Invert", "true") +
        Param("Texture/Pattern/TexturingMode", "1") + Param("Texture/Pattern/Strength", "1") +
        Param("PressureTexture/Strength/", "true") +
        Param("Texture/Strength/Sensor", "<params id=\"pressure\"><curve>0,0.2;1,1;</curve></params>") +
        Param("PaintOpSettings/isAirbrushing", "true") + Param("PaintOpSettings/rate", "120");
    const BrushImportReport r = ImportBrushFile(
        WriteBytes(tmp.filePath("tex.kpp"), BuildKpp(PresetWithParams("paintbrush", round, texture))),
        tmp.filePath("tips"));
    assert(r.ok && r.error.isEmpty());
    const BrushPreset& p = r.presets[0];
    assert(p.params.texture && p.params.texture->Width() == 4 && p.params.texture->Height() == 4);
    // Invertido: preto (0) vira 255 de máscara, branco vira 0.
    assert(p.params.texture->Mask()[0] == 255 && p.params.texture->Mask()[3] == 0);
    assert(p.params.texture_mode == BrushTextureMode::Subtract && p.params.texture_strength == 1.0);
    assert(p.params.texture_min_strength_ratio == 0.2);
    assert(QFile::exists(QString::fromStdString(p.texture_path)));
    assert(p.params.airbrush && p.params.airbrush_rate == 120.0);
}

std::vector<uint8_t> FromQBytes(const QByteArray& bytes) {
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

void TestBundle() {
    std::cout << "[6] .bundle: presets com ponta de brushes/, ponta solta sozinha, nomes com espaço..." << std::endl;
    QTemporaryDir tmp;
    const std::vector<GbrSpec> frames = {GrayGbr(8, 8, 7, "q1"), GrayGbr(8, 8, 8, "q2")};
    const GbrSpec loose = GrayGbr(6, 4, 9, "Solta");
    const QString stamp = "<Brush type=\"gbr_brush\" filename=\"hearts.gih\" spacing=\"0.25\" scale=\"1\"/>";
    const QString round = "<Brush type=\"auto_brush\" spacing=\"0.1\"><MaskGenerator diameter=\"60\"/></Brush>";
    const auto bundle = ZipTest::BuildZip({
        {"mimetype", ZipTest::Bytes("application/x-krita-resourcebundle"), false},
        {"brushes/hearts.gih", BuildGih("GIMP Brush Pipe", frames), true},
        {"brushes/solta.gbr", BuildGbr(loose), true},
        {"paintoppresets/z) Stamp Hearts.kpp", FromQBytes(BuildKpp(PresetXml("z)_Stamp_Hearts", stamp, ""))), true},
        {"paintoppresets/v) Chrome.kpp", FromQBytes(BuildKpp(PresetXml("v)_Chrome", round, ""))), true},
        {"META-INF/manifest.xml", ZipTest::Bytes("<manifest/>"), true},
        {"brushes/extra/", {}, false},   // entrada de pasta: não é ponta nem erro
        {"paintoppresets/MAIUSC.KPP", FromQBytes(BuildKpp(PresetXml("Maiusc", round, ""))), true},
    });
    const QString path = WriteBytes(tmp.filePath("teste.bundle"), ToQBytes(bundle));
    BrushImportReport r = ImportBrushFile(path, tmp.filePath("tips"));
    assert(r.ok && r.skipped_invalid == 0 && r.error.isEmpty());
    assert(r.presets.size() == 4);   // 3 presets (.KPP também) + a ponta solta (hearts não repete)
    assert(r.presets[0].name == "z) Stamp Hearts");
    assert(r.presets[2].name == "Maiusc");
    assert(r.presets[0].params.custom_tip->Mask() == frames[0].pixels);
    assert(r.presets[0].params.tip_frames.size() == 2);
    assert(r.presets[1].name == "v) Chrome" && !r.presets[1].params.custom_tip);
    assert(r.presets[1].params.size == 60.0);
    assert(r.presets[3].name == "Solta" && r.presets[3].params.custom_tip->Mask() == loose.pixels);

    // Zip que não é bundle do Krita.
    const auto other = ZipTest::BuildZip({{"mimetype", ZipTest::Bytes("application/epub+zip"), false}});
    r = ImportBrushFile(WriteBytes(tmp.filePath("livro.bundle"), ToQBytes(other)), tmp.filePath("tips"));
    assert(!r.ok && r.error.contains("Krita"));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestGbrAndGih();
    TestRgbaGbr();
    TestKppEmbeddedTip();
    TestKppAutoBrush();
    TestKppOldFormatAndRefusals();
    TestBundle();
    TestKritaDynamics();
    TestKritaSketch();
    TestKritaTexture();
    std::cout << "[PASS] KritaBrushImport: all 9 checks passed." << std::endl;
    return 0;
}
