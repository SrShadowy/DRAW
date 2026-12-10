// SPEC-005 §8 — importar .abr: um PNG por ponta em tips/, um preset por ponta com nome, tamanho e
// espaçamento mapeados, e a ponta recarregada do PNG idêntica à máscara (até o teto de 512 px).
#include "../src/brush/brush_tip.hpp"
#include "../src/ui/brush/abr_brush_import.hpp"
#include "../src/ui/qt_bridge/brush_tip_qt_adapter.hpp"
#include "abr_test_builder.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>
#include <set>

using namespace Draw;
using namespace AbrTest;

namespace {

QString WriteFile(const QTemporaryDir& dir, const QString& name, const std::vector<uint8_t>& bytes) {
    const QString path = dir.filePath(name);
    QFile file(path);
    assert(file.open(QIODevice::WriteOnly));
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<qint64>(bytes.size()));
    file.close();
    return path;
}

void TestV2PresetsAndPngRoundTrip() {
    std::cout << "[1] v2: presets com nome/tamanho/espaçamento; PNG recarregado = máscara..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    V12Record computed;
    computed.type = 1;
    V12Record named;
    named.tip = MakeTip(24, 10, 1, Encoding::PackBits8);
    named.tip.name_units = {0x0047, 0x0072, 0x00E3, 0x006F};   // "Grão"
    named.tip.spacing = 40;
    V12Record unnamed;
    unnamed.tip = MakeTip(9, 30, 2, Encoding::Raw8);
    unnamed.tip.spacing = 1500;   // acima do teto: limitado a 1000% (F19, = kMaxSpacing do coop)
    const QString abr = WriteFile(tmp, "Meus Pincéis.abr", BuildV12(2, {computed, named, unnamed}));
    const QString tips_dir = tmp.filePath("brushes/tips");

    const BrushImportReport report = BuildAbrPresets(abr, tips_dir);
    assert(report.ok && report.error.isEmpty());
    assert(report.skipped_computed == 1 && report.skipped_invalid == 0);
    assert(report.presets.size() == 2);

    const BrushPreset& a = report.presets[0];
    assert(a.name == "Gr\xC3\xA3o");
    assert(a.category == "Custom" && !a.is_builtin);
    assert(a.params.size == 24.0);
    assert(a.params.spacing == 0.4);
    const BrushPreset& b = report.presets[1];
    assert(QString::fromStdString(b.name) == QString::fromUtf8("Meus Pincéis 002"));
    assert(b.params.size == 30.0);
    assert(b.params.spacing == 10.0);
    assert(a.id != b.id && !a.id.empty());

    const std::vector<const TipSpec*> want = {&named.tip, &unnamed.tip};
    for (std::size_t i = 0; i < report.presets.size(); ++i) {
        const BrushPreset& p = report.presets[i];
        const QFileInfo png(QString::fromStdString(p.tip_image_path));
        assert(png.exists() && png.absolutePath() == QDir(tips_dir).absolutePath());
        // Nome de arquivo só com caracteres seguros, mesmo com espaço/acento no .abr.
        assert(!png.fileName().contains(' ') && png.fileName().startsWith("Meus_Pinc_is_"));
        assert(p.params.custom_tip != nullptr);
        assert(p.params.custom_tip->Width() == want[i]->width);
        assert(p.params.custom_tip->Height() == want[i]->height);
        assert(p.params.custom_tip->Mask() == want[i]->mask);
        // O caminho de recarga (o mesmo do draw_brushes.json) devolve a mesma ponta.
        const auto reloaded = BrushTipFromImageFile(p.tip_image_path);
        assert(reloaded && reloaded->Mask() == want[i]->mask);
    }
}

void TestV6NamesAndLargeTip() {
    std::cout << "[2] v6: nomes '<arquivo> NNN', espaçamento padrão, ponta > 512 px reduzida..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const TipSpec large = MakeTip(600, 12, 3, Encoding::Raw8);
    const TipSpec small = MakeTip(5, 5, 4, Encoding::PackBits8);
    const QString abr = WriteFile(tmp, "set.abr", BuildV6(6, 2, {large, small}));
    const BrushImportReport report = BuildAbrPresets(abr, tmp.filePath("tips"));
    assert(report.ok && report.presets.size() == 2);
    assert(report.presets[0].name == "set 001" && report.presets[1].name == "set 002");
    for (const BrushPreset& p : report.presets) {
        assert(p.params.spacing == 0.25);
    }
    assert(report.presets[0].params.size == 600.0);
    assert(report.presets[0].params.custom_tip->Width() == kDefaultMaxTipDimension);
    assert(report.presets[1].params.custom_tip->Mask() == small.mask);

    std::set<std::string> ids;
    for (const BrushPreset& p : report.presets) ids.insert(p.id);
    assert(ids.size() == report.presets.size());
}

void TestRefusedFileWritesNothing() {
    std::cout << "[3] arquivo recusado não cria pasta nem PNG..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const QString abr = WriteFile(tmp, "lixo.abr", {0, 9, 0, 1, 2, 3});
    const QString tips_dir = tmp.filePath("tips");
    const BrushImportReport report = BuildAbrPresets(abr, tips_dir);
    assert(!report.ok && report.presets.empty() && !report.error.isEmpty());
    assert(!QDir(tips_dir).exists());

    const BrushImportReport missing = BuildAbrPresets(tmp.filePath("nao_existe.abr"), tips_dir);
    assert(!missing.ok && !missing.error.isEmpty());
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestV2PresetsAndPngRoundTrip();
    TestV6NamesAndLargeTip();
    TestRefusedFileWritesNothing();
    std::cout << "[PASS] AbrImport: all 3 checks passed." << std::endl;
    return 0;
}
