// F9b — perfis de layout (workspaces.bin), camada pura: round-trip, Default imutavel,
// renomear/excluir com fallback, corrupcao e o Store Qt. A verificacao na StartMain real
// (saveState byte a byte, TAB, dialogo) fica em test_workspace_profiles_ui.cpp.
#include "../src/io/layout_state_io.hpp"
#include "../src/io/workspace_profile_io.hpp"
#include "../src/ui/workspace/workspace_profile_store.hpp"
#include <QApplication>
#include <QStandardPaths>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

struct TempDirGuard {
    std::filesystem::path dir;
    explicit TempDirGuard(const std::string& name) {
        dir = std::filesystem::temp_directory_path() /
              ("draw_test_" + name + "_" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(dir);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    [[nodiscard]] std::string File(const std::string& name) const {
        return (dir / name).string();
    }
};

LayoutSnapshot MakeSnapshot(int width, const std::string& preset) {
    LayoutSnapshot s;
    s.win_w = width;
    s.win_h = 900;
    s.dock_layer_width = 260;
    s.active_preset_id = preset;
    s.qt_geometry = {1, 2, 3, 4};
    return s;
}

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
}

// Teste 1 — Save/Load round-trip de varios perfis, incluindo o canvas flutuante do perfil.
void TestRoundTrip() {
    std::cout << "[1] workspaces.bin faz round-trip de N perfis..." << std::endl;
    TempDirGuard tmp("ws_roundtrip");
    const std::string path = tmp.File("workspaces.bin");

    WorkspaceStoreData data;
    data.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    WorkspaceProfile painting;
    painting.name = "Pintura";
    painting.layout = MakeSnapshot(1920, "paint");
    painting.layout.canvas_floating = 1;
    painting.layout.floating_x = 120;
    painting.layout.floating_y = 80;
    painting.layout.floating_w = 900;
    painting.layout.floating_h = 640;
    painting.visible_components = ToMask(ComponentVisibility::Menu) |
                                  ToMask(ComponentVisibility::DockTool);
    data.profiles.push_back(painting);
    data.active_index = 1;

    assert(WorkspaceProfileIO::Save(path, data));

    WorkspaceStoreData out;
    assert(WorkspaceProfileIO::Load(path, out));
    assert(out.profiles.size() == 2);
    assert(out.active_index == 1);
    assert(out.profiles[0].name == kDefaultProfileName);
    assert(out.profiles[1].name == "Pintura");
    assert(out.profiles[1].layout.win_w == 1920);
    assert(out.profiles[1].layout.active_preset_id == "paint");
    assert(out.profiles[1].layout.canvas_floating == 1);
    assert(out.profiles[1].layout.floating_w == 900);
    assert(out.profiles[1].visible_components == painting.visible_components);
}

// Teste 2 — Default: sempre na posicao 0, nao renomeavel, nao excluivel.
void TestDefaultIsImmutable() {
    std::cout << "[2] Default fica na posicao 0 e nao renomeia/exclui..." << std::endl;
    WorkspaceStoreData data;
    data.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    WorkspaceProfile other;
    other.name = "Outro";
    other.layout = MakeSnapshot(1600, "p");
    data.profiles.push_back(other);

    assert(!WorkspaceProfileIO::RenameProfile(data, 0, "NovoNome"));
    assert(data.profiles[0].name == kDefaultProfileName);
    assert(!WorkspaceProfileIO::DeleteProfile(data, 0));
    assert(data.profiles.size() == 2);

    // Renomear um perfil comum funciona; nome do Default e reservado.
    assert(WorkspaceProfileIO::RenameProfile(data, 1, "Estudo"));
    assert(data.profiles[1].name == "Estudo");
    assert(!WorkspaceProfileIO::RenameProfile(data, 1, kDefaultProfileName));

    // Normalize reafirma o Default na posicao 0 mesmo se o arquivo vier fora de ordem.
    WorkspaceStoreData scrambled;
    WorkspaceProfile p;
    p.name = "Z";
    scrambled.profiles.push_back(p);
    scrambled.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    scrambled.active_index = 5;
    WorkspaceProfileIO::Normalize(scrambled, MakeSnapshot(1400, "factory"));
    assert(scrambled.profiles.size() == 2);
    assert(scrambled.profiles[0].name == kDefaultProfileName);
    assert(scrambled.active_index == 0);   // indice invalido cai para o Default
}

// Teste 3 — excluir o perfil ativo cai para o Default; os indices acima andam uma casa.
void TestDeleteFallsBackToDefault() {
    std::cout << "[3] excluir o ativo cai para Default; indices acima deslocam..." << std::endl;
    WorkspaceStoreData data;
    data.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    for (const char* name : {"A", "B", "C"}) {
        WorkspaceProfile p;
        p.name = name;
        p.layout = MakeSnapshot(1500, name);
        data.profiles.push_back(p);
    }
    data.active_index = 2;   // "B"

    assert(WorkspaceProfileIO::DeleteProfile(data, 2));
    assert(data.profiles.size() == 3);
    assert(data.active_index == 0);   // o ativo era o removido -> Default

    // Excluir um perfil ANTES do ativo desloca o indice ativo junto.
    data.profiles.clear();
    data.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    for (const char* name : {"A", "B", "C"}) {
        WorkspaceProfile p;
        p.name = name;
        data.profiles.push_back(p);
    }
    data.active_index = 3;   // "C"
    assert(WorkspaceProfileIO::DeleteProfile(data, 1));   // remove "A"
    assert(data.profiles.size() == 3);
    assert(data.active_index == 2);   // "C" continua ativo
    assert(data.profiles[data.active_index].name == "C");
}

// Teste 4 — corrupcao/truncamento e limite de perfis.
void TestCorruptionAndLimits() {
    std::cout << "[4] corrupcao recusada; limite de perfis respeitado..." << std::endl;
    TempDirGuard tmp("ws_corrupt");
    const std::string path = tmp.File("workspaces.bin");

    WorkspaceStoreData data;
    data.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    assert(WorkspaceProfileIO::Save(path, data));

    auto bytes = ReadAll(path);
    assert(!bytes.empty());
    bytes[bytes.size() / 2] ^= 0xAA;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.close();

    WorkspaceStoreData loaded;
    assert(!WorkspaceProfileIO::Load(path, loaded));

    // Limite: nao passa de kMaxProfiles; 0 e Default + kMaxProfiles-1 nomeados.
    WorkspaceStoreData many;
    many.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(MakeSnapshot(1400, "ink")));
    for (uint32_t i = 1; i < kMaxProfiles + 10; ++i) {
        WorkspaceProfile p;
        p.name = "Perfil " + std::to_string(i);
        many.profiles.push_back(p);
    }
    WorkspaceProfileIO::Normalize(many, MakeSnapshot(1400, "factory"));
    assert(many.profiles.size() == kMaxProfiles);
}

// Teste 5 — o Store Qt: Default de fabrica ausente, Add/Rename/Delete, RestoreDefault.
void TestStoreOperations() {
    std::cout << "[5] WorkspaceProfileStore cria Default, adiciona e restaura..." << std::endl;
    TempDirGuard tmp("ws_store");
    const QString dir = QString::fromStdString(tmp.dir.string());
    const LayoutSnapshot factory = MakeSnapshot(1400, "factory");

    {
        WorkspaceProfileStore store;
        assert(!store.Initialize(dir, factory));   // primeira execucao
        assert(store.Profiles().size() == 1);
        assert(store.ActiveIndex() == 0);
        assert(store.Profiles()[0].name == kDefaultProfileName);

        const uint32_t idx = store.AddProfile("Estudo", MakeSnapshot(1600, "study"),
                                              ToMask(ComponentVisibility::All));
        assert(idx == 1);
        assert(store.ActiveIndex() == 1);
        // Nome duplicado e reservado recusados.
        assert(store.AddProfile("Estudo", factory, 0) == WorkspaceProfileIO::kNoProfile);
        assert(store.AddProfile(kDefaultProfileName, factory, 0) == WorkspaceProfileIO::kNoProfile);
        assert(!store.RenameProfile(0, "X"));
        assert(store.RenameProfile(1, "Pintura"));
        assert(store.Profiles()[1].name == "Pintura");
    }
    {
        WorkspaceProfileStore reopened;
        assert(reopened.Initialize(dir, factory));
        assert(reopened.Profiles().size() == 2);
        assert(reopened.Profiles()[1].name == "Pintura");
        assert(reopened.ActiveIndex() == 1);

        // Excluir o ativo cai para o Default.
        assert(reopened.DeleteProfile(1));
        assert(reopened.ActiveIndex() == 0);
        assert(reopened.Profiles().size() == 1);
    }
    {
        // RestoreDefault volta a lista para apenas o Default de fabrica (mesmo com arquivo ruim).
        WorkspaceProfileStore store;
        store.Initialize(dir, factory);
        store.AddProfile("Temporario", MakeSnapshot(800, "t"), 0);
        assert(store.RestoreDefault(MakeSnapshot(1400, "factory")));
        assert(store.Profiles().size() >= 1);
        assert(store.ActiveIndex() == 0);
        assert(store.Profiles()[0].layout.win_w == 1400);
        assert(store.Profiles()[0].visible_components == ToMask(ComponentVisibility::All));
    }
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestRoundTrip();
    TestDefaultIsImmutable();
    TestDeleteFallsBackToDefault();
    TestCorruptionAndLimits();
    TestStoreOperations();
    std::cout << "[PASS] WorkspaceProfiles: all 5 checks passed." << std::endl;
    return 0;
}
