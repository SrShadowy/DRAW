// F21i — armazenamento por pincel (<config>/brushes): ida e volta bit a bit na ordem da paleta,
// regravação só do que mudou, remoção sem órfãos, migração do draw_brushes.json antigo (com as
// pontas em PNG), arquivo truncado/corrompido recusado sem derrubar os outros, queda simulada no
// meio de uma gravação e entrada maliciosa na ordem ignorada.
#include "../src/io/brush_store.hpp"
#include "../src/io/atomic_file.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/brush/brush_param_catalog.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace Draw;
namespace fs = std::filesystem;

namespace {

constexpr int kFakePngSide = 6;
constexpr uint8_t kFakePngValue = 123;

fs::path TempDir(const char* stem) {
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    if (ec) {
        base = "/tmp";
    }
    std::random_device random;
    const fs::path dir = base / (std::string(stem) + "_" + std::to_string(random()));
    fs::create_directories(dir, ec);
    return dir;
}

bool SameParams(const BrushParams& a, const BrushParams& b) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if (desc.get(a) != desc.get(b)) {
            return false;
        }
    }
    return true;
}

bool SameMask(const BrushTipPtr& a, const BrushTipPtr& b) {
    if (!a || !b) {
        return !a && !b;
    }
    return a->Width() == b->Width() && a->Height() == b->Height() && a->Mask() == b->Mask();
}

BrushPreset MakePreset(const std::string& id, double size, uint8_t ink) {
    BrushPreset preset;
    preset.id = id;
    preset.name = "Pincel " + id;
    preset.category = "Custom";
    preset.params.size = size;
    preset.params.spacing = 0.31;
    preset.tool_panel_hidden = {BrushParamId::Density};
    preset.params.custom_tip = BrushTip::FromMask(5, 7, std::vector<uint8_t>(35, ink), "ponta");
    preset.params.tip_frames = {preset.params.custom_tip,
                                BrushTip::FromMask(5, 7, std::vector<uint8_t>(35, ink / 2), "quadro")};
    preset.params.texture = BrushTip::FromMask(3, 3, std::vector<uint8_t>(9, ink / 3), "textura");
    return preset;
}

std::vector<BrushPreset> SampleSet() {
    BrushPreset builtin = MakePreset("embutido", 10, 1);
    builtin.is_builtin = true;   // não vai para o disco
    // Ids com caractere fora do ASCII seguro e repetido (nome de arquivo com sufixo).
    return {builtin, MakePreset("user_a", 11.5, 200), MakePreset("ação/b", 22, 150),
            MakePreset("user_a", 33, 90)};
}

void AssertSameAsSaved(const std::vector<BrushPreset>& saved, const std::vector<BrushPreset>& loaded) {
    std::vector<const BrushPreset*> custom;
    for (const BrushPreset& p : saved) {
        if (!p.is_builtin) {
            custom.push_back(&p);
        }
    }
    assert(loaded.size() == custom.size());
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        const BrushPreset& a = *custom[i];
        const BrushPreset& b = loaded[i];
        assert(a.id == b.id && a.name == b.name && a.category == b.category && !b.is_builtin);
        assert(SameParams(a.params, b.params));
        assert(a.tool_panel_hidden == b.tool_panel_hidden);
        assert(SameMask(a.params.custom_tip, b.params.custom_tip));
        assert(SameMask(a.params.texture, b.params.texture));
        assert(a.params.tip_frames.size() == b.params.tip_frames.size());
        for (std::size_t f = 0; f < a.params.tip_frames.size(); ++f) {
            assert(SameMask(a.params.tip_frames[f], b.params.tip_frames[f]));
        }
    }
}

std::size_t CountWithSuffix(const fs::path& dir, const std::string& suffix) {
    std::size_t count = 0;
    for (const fs::directory_entry& entry : fs::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        if (name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            ++count;
        }
    }
    return count;
}

void TestRoundTripAndOrder() {
    std::cout << "[1] ida e volta bit a bit, na ordem, sem o embutido\n";
    const fs::path store = TempDir("draw_store_rt") / kBrushStoreFolder;
    const std::vector<BrushPreset> set = SampleSet();
    BrushStoreReport report;
    assert(SaveBrushStore(store.string(), set, &report));
    assert(report.written == 3 && report.failed == 0);
    assert(HasBrushStore(store.string()));
    assert(CountWithSuffix(store, kBrushFileExtension) == 3);

    std::vector<BrushPreset> loaded;
    LoadBrushStore(store.string(), loaded, &report);
    assert(report.skipped == 0);
    AssertSameAsSaved(set, loaded);

    std::cout << "[2] gravar de novo sem mudança nao reescreve nada\n";
    assert(SaveBrushStore(store.string(), set, &report));
    assert(report.written == 0 && report.unchanged == 3);

    std::cout << "[3] remover um pincel apaga o arquivo dele (e o .bak)\n";
    std::vector<BrushPreset> fewer = set;
    fewer[1].params.size = 12;   // muda e ganha .bak
    assert(SaveBrushStore(store.string(), fewer, &report) && report.written == 1);
    fewer.erase(fewer.begin() + 1);
    assert(SaveBrushStore(store.string(), fewer, &report));
    assert(report.removed == 1 && CountWithSuffix(store, kBrushFileExtension) == 2);
    // Id repetido: o 2º "user_a" passa a ser user_a.drawbrush e o user_a_2 some (com o .bak).
    assert(!fs::exists(store / "user_a_2.drawbrush") && !fs::exists(store / "user_a_2.drawbrush.bak"));
    loaded.clear();
    LoadBrushStore(store.string(), loaded);
    AssertSameAsSaved(fewer, loaded);
    fs::remove_all(store.parent_path());
}

void TestCorruptAndCrash() {
    std::cout << "[4] arquivo truncado: os outros abrem; sem .bak vira .corrupt\n";
    const fs::path store = TempDir("draw_store_bad") / kBrushStoreFolder;
    std::vector<BrushPreset> set = SampleSet();
    assert(SaveBrushStore(store.string(), set));
    const fs::path victim = store / "user_a.drawbrush";
    assert(fs::exists(victim));
    fs::resize_file(victim, fs::file_size(victim) / 2);

    std::vector<BrushPreset> loaded;
    BrushStoreReport report;
    LoadBrushStore(store.string(), loaded, &report);
    assert(report.skipped == 1 && loaded.size() == 2);
    assert(!fs::exists(victim) && fs::exists(victim.string() + kBrushCorruptSuffix));

    std::cout << "[5] gravar depois nao apaga o .corrupt\n";
    loaded.insert(loaded.begin(), set.front());
    assert(SaveBrushStore(store.string(), loaded));
    assert(fs::exists(victim.string() + kBrushCorruptSuffix));

    std::cout << "[6] arquivo estragado com .bak: le a versao anterior\n";
    std::vector<BrushPreset> changed = loaded;
    changed[1].params.size = 77;   // gera .bak do arquivo anterior
    assert(SaveBrushStore(store.string(), changed));
    const fs::path second = store / "a____o_b.drawbrush";
    assert(fs::exists(second) && fs::exists(second.string() + kBrushBackupSuffix));
    { std::ofstream junk(second, std::ios::binary | std::ios::trunc); junk << "lixo"; }
    std::vector<BrushPreset> recovered;
    LoadBrushStore(store.string(), recovered, &report);
    assert(report.skipped == 0 && recovered.size() == 2);
    assert(recovered[0].id == loaded[1].id && recovered[0].params.size == loaded[1].params.size);

    std::cout << "[7] queda no meio da gravacao: destino intacto, outros intactos\n";
    {
        AtomicFileWriter writer((store / "user_a.drawbrush").string());
        assert(writer.IsOpen());
        writer.Stream() << "meio arquivo";
        // sai do escopo sem Commit: simula a queda antes de renomear
    }
    std::vector<BrushPreset> after_crash;
    LoadBrushStore(store.string(), after_crash, &report);
    assert(report.skipped == 0 && after_crash.size() == 2);
    fs::remove_all(store.parent_path());
}

void TestOrderIsUntrusted() {
    std::cout << "[8] ordem com caminho fora da pasta e ignorada; arquivo sem ordem entra por nome\n";
    const fs::path root = TempDir("draw_store_order");
    const fs::path store = root / kBrushStoreFolder;
    assert(SaveBrushStore(store.string(), SampleSet()));
    assert(SaveBrushFile((root / "fora.drawbrush").string(), MakePreset("fora", 5, 10)));
    assert(SaveBrushFile((store / "zz_solto.drawbrush").string(), MakePreset("solto", 6, 20)));
    {
        std::ofstream order(store / kBrushStoreOrderFile, std::ios::trunc);
        order << "[\"../fora.drawbrush\", \"user_a_2.drawbrush\", \"/etc/passwd\"]";
    }
    std::vector<BrushPreset> loaded;
    LoadBrushStore(store.string(), loaded);
    assert(loaded.size() == 4);
    assert(loaded[0].params.size == 33);       // user_a_2 primeiro (está na ordem)
    assert(loaded[3].id == "solto");          // fora da ordem: por nome, no fim
    for (const BrushPreset& p : loaded) {
        assert(p.id != "fora");
    }
    fs::remove_all(root);
}

BrushTipPtr FakePngLoader(const std::string& path, int /*max_dimension*/) {
    if (!fs::exists(path)) {
        return nullptr;
    }
    return BrushTip::FromMask(kFakePngSide, kFakePngSide,
                              std::vector<uint8_t>(kFakePngSide * kFakePngSide, kFakePngValue), path);
}

void TestMigration() {
    std::cout << "[9] migracao do draw_brushes.json: pontas em PNG entram no .drawbrush, JSON vira .bak\n";
    BrushTip::SetImageFileLoader(&FakePngLoader);
    const fs::path config = TempDir("draw_store_migrate");
    const fs::path png = config / "tips" / "ponta.png";
    fs::create_directories(png.parent_path());
    { std::ofstream(png) << "png"; }

    BrushPreset with_png = MakePreset("legado_png", 18, 0);
    with_png.params.custom_tip.reset();
    with_png.params.tip_frames.clear();
    with_png.params.texture.reset();
    with_png.tip_image_path = png.string();
    BrushPreset plain = MakePreset("legado_simples", 9, 0);
    plain.params.custom_tip.reset();
    plain.params.tip_frames.clear();
    plain.params.texture.reset();
    const fs::path legacy = config / kLegacyBrushJsonFile;
    assert(SaveBrushPresetsJson(legacy.string(), {with_png, plain}));

    assert(MigrateLegacyBrushJson(config.string()) == BrushStoreMigration::Migrated);
    assert(!fs::exists(legacy) && fs::exists(legacy.string() + kBrushBackupSuffix));
    assert(MigrateLegacyBrushJson(config.string()) == BrushStoreMigration::NotNeeded);

    fs::remove(png);   // o pincel não depende mais do PNG
    std::vector<BrushPreset> loaded;
    LoadBrushStore(BrushStoreDirectory(config.string()), loaded);
    assert(loaded.size() == 2 && loaded[0].id == "legado_png" && loaded[1].id == "legado_simples");
    assert(loaded[0].params.custom_tip && loaded[0].params.custom_tip->Width() == kFakePngSide);
    assert(loaded[0].params.custom_tip->Mask()[0] == kFakePngValue);
    assert(loaded[0].params.size == 18 && !loaded[1].params.custom_tip);

    std::cout << "[10] JSON antigo ilegivel: migracao falha e nada e renomeado\n";
    const fs::path broken = TempDir("draw_store_broken");
    { std::ofstream(broken / kLegacyBrushJsonFile) << "{nao e json"; }
    assert(MigrateLegacyBrushJson(broken.string()) == BrushStoreMigration::Failed);
    assert(fs::exists(broken / kLegacyBrushJsonFile));
    assert(!HasBrushStore(BrushStoreDirectory(broken.string())));
    BrushTip::SetImageFileLoader(nullptr);
    fs::remove_all(config);
    fs::remove_all(broken);
}

} // namespace

int main(int /*argc*/, char** /*argv*/) {
    TestRoundTripAndOrder();
    TestCorruptAndCrash();
    TestOrderIsUntrusted();
    TestMigration();
    std::cout << "BrushStore: OK\n";
    return 0;
}
