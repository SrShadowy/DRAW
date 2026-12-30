// F12 — ShortcutRegistry (tabela acao -> 3 combinacoes) e o apendice de atalhos do settings.bin.
// Nivel puro: sem janela. O comportamento na StartMain real fica em test_shortcuts_ui.cpp.
#include "../src/io/user_settings_io.hpp"
#include "../src/io/user_settings_shortcuts_io.hpp"
#include "../src/ui/shortcuts/shortcut_registry.hpp"
#include <QGuiApplication>
#include <QKeySequence>
#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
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

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
}

void WriteAll(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

QKeySequence Seq(const char* text) {
    return QKeySequence::fromString(QString::fromLatin1(text), QKeySequence::PortableText);
}

bool FindsAction(const ShortcutRegistry& reg, const char* text, ShortcutAction expected) {
    const auto found = reg.Find(Seq(text));
    return found.has_value() && *found == expected;
}

// Teste 1 — sem nenhuma configuracao, a tabela e exatamente a de antes da F12 (keymap_manager,
// menu_builder e startmain.ui).
void TestDefaultsMatchPreviousBehavior() {
    std::cout << "[1] padroes identicos aos atalhos anteriores..." << std::endl;
    const ShortcutRegistry reg;
    struct Expected {
        const char* key;
        ShortcutAction action;
    };
    const Expected expected[] = {
        {"P", ShortcutAction::ToolPen},           {"B", ShortcutAction::ToolBrush},
        {"I", ShortcutAction::ToolEyedropper},    {"V", ShortcutAction::ToolMove},
        {"G", ShortcutAction::ToolBucket},        {"M", ShortcutAction::ToolSelectRect},
        {"S", ShortcutAction::ToolSelectLasso},   {"L", ShortcutAction::ToolSelectLasso},
        {"W", ShortcutAction::ToolSelectWand},    {"E", ShortcutAction::ToggleEraser},
        {"X", ShortcutAction::SwapColors},        {"C", ShortcutAction::ToggleTransparent},
        {"Ctrl+N", ShortcutAction::FileNew},      {"Ctrl+O", ShortcutAction::FileOpen},
        {"Ctrl+S", ShortcutAction::FileSave},     {"Ctrl+Shift+S", ShortcutAction::FileSaveAs},
        {"Ctrl+E", ShortcutAction::FileExport},   {"Ctrl+W", ShortcutAction::FileCloseTab},
        {"Ctrl+Shift+O", ShortcutAction::FileImport}, {"Ctrl+Q", ShortcutAction::FileQuit},
        {"Ctrl+Z", ShortcutAction::EditUndo},     {"Ctrl+Y", ShortcutAction::EditRedo},
        {"Ctrl+Shift+Z", ShortcutAction::EditRedo}, {"Ctrl+T", ShortcutAction::EditTransform},
        {"Ctrl+G", ShortcutAction::EditGroup},    {"Ctrl+A", ShortcutAction::SelectAll},
        {"Ctrl+D", ShortcutAction::SelectDeselect}, {"Ctrl+Shift+I", ShortcutAction::SelectInvert},
        {"Alt+Del", ShortcutAction::SelectFill},  {"Del", ShortcutAction::SelectClear},
        {"Ctrl++", ShortcutAction::ViewZoomIn},   {"Ctrl+=", ShortcutAction::ViewZoomIn},
        {"Ctrl+-", ShortcutAction::ViewZoomOut},  {"Ctrl+_", ShortcutAction::ViewZoomOut},
        {"Home", ShortcutAction::ViewReset},      {"Ctrl+0", ShortcutAction::ViewReset},
        {"Backspace", ShortcutAction::SelectClear}, {"Alt+Backspace", ShortcutAction::SelectFill},
        {"F3", ShortcutAction::ViewPerfMonitor},  {"F9", ShortcutAction::ViewPerfMonitor},
        {"H", ShortcutAction::ViewFlip},
        {"Ctrl+Shift+F", ShortcutAction::ViewFloatingCanvas},
        {"Ctrl+Shift+K", ShortcutAction::ViewGrayscale},
        {"Ctrl+Shift+N", ShortcutAction::LayerNew}, {"Ctrl+Alt+B", ShortcutAction::LayerColor},
        {"Ctrl+Shift+B", ShortcutAction::FilterBrightnessContrast},
        {"Ctrl+Shift+U", ShortcutAction::FilterHueSaturation},
        {"Ctrl+Shift+G", ShortcutAction::FilterGaussianBlur},
        {"Ctrl+,", ShortcutAction::AppPreferences}, {"F12", ShortcutAction::AppLogs},
    };
    for (const auto& e : expected) {
        assert(FindsAction(reg, e.key, e.action));
    }
    // Recortar/Copiar/Colar: as combinacoes da plataforma, como QAction::setShortcut(StandardKey).
    const auto copy = QKeySequence::keyBindings(QKeySequence::Copy);
    assert(!copy.isEmpty());
    assert(reg.ActiveSequences(ShortcutAction::EditCopy).first() == copy.first());
    // Acoes que nao tinham tecla continuam sem tecla.
    assert(reg.ActiveSequences(ShortcutAction::ToolAirbrush).isEmpty());
    assert(reg.ActiveSequences(ShortcutAction::ToolLineworkPen).isEmpty());
    assert(reg.ToOverrides().empty());
}

// Teste 2 — a tabela de fabrica nao tem combinacao repetida nem reservada.
void TestDefaultsHaveNoConflicts() {
    std::cout << "[2] padroes sem conflito e sem tecla reservada..." << std::endl;
    const ShortcutRegistry reg;
    std::set<QString> seen;
    for (const auto& info : AllShortcutActions()) {
        for (const auto& sequence : reg.ActiveSequences(info.action)) {
            assert(!ShortcutRegistry::IsReserved(sequence));
            const QString text = sequence.toString(QKeySequence::PortableText);
            assert(seen.insert(text).second);
        }
    }
}

// Teste 3 — 3 combinacoes da mesma acao valem juntas; limpar uma nao afeta as outras duas.
void TestThreeBindsPerAction() {
    std::cout << "[3] tres combinacoes simultaneas por acao..." << std::endl;
    ShortcutRegistry reg;
    assert(reg.Assign(ShortcutAction::ToolPen, 1, Seq("F1")).Ok());
    assert(reg.Assign(ShortcutAction::ToolPen, 2, Seq("Ctrl+1")).Ok());
    assert(FindsAction(reg, "P", ShortcutAction::ToolPen));
    assert(FindsAction(reg, "F1", ShortcutAction::ToolPen));
    assert(FindsAction(reg, "Ctrl+1", ShortcutAction::ToolPen));
    assert(reg.ActiveSequences(ShortcutAction::ToolPen).size() == 3);

    reg.Clear(ShortcutAction::ToolPen, 1);
    assert(!reg.Find(Seq("F1")).has_value());
    assert(FindsAction(reg, "P", ShortcutAction::ToolPen));
    assert(FindsAction(reg, "Ctrl+1", ShortcutAction::ToolPen));
}

// Teste 4 — conflito recusado nomeando a acao ocupante; nada muda na tabela.
void TestConflictIsRefused() {
    std::cout << "[4] conflito recusado, ocupante nomeado, bind antigo mantido..." << std::endl;
    ShortcutRegistry reg;
    const ShortcutRegistry before = reg;
    const auto result = reg.Assign(ShortcutAction::ToolPen, 0, Seq("B"));
    assert(result.status == ShortcutAssignStatus::Conflict);
    assert(result.occupant == ShortcutAction::ToolBrush);
    assert(reg == before);
    assert(FindsAction(reg, "P", ShortcutAction::ToolPen));
    assert(FindsAction(reg, "B", ShortcutAction::ToolBrush));

    // A mesma combinacao em outro slot da propria acao tambem e recusada.
    const auto same = reg.Assign(ShortcutAction::ToolSelectLasso, 2, Seq("S"));
    assert(same.status == ShortcutAssignStatus::Conflict);
    assert(same.occupant == ShortcutAction::ToolSelectLasso);
    // Reatribuir a combinacao ao proprio slot e um no-op valido.
    assert(reg.Assign(ShortcutAction::ToolSelectLasso, 0, Seq("S")).Ok());
    assert(reg == before);
}

// Teste 5 — TAB/Shift+TAB/Espaco reservados; sequencia de varias combinacoes recusada.
void TestReservedAndInvalid() {
    std::cout << "[5] TAB e Espaco reservados, sequencia multipla recusada..." << std::endl;
    ShortcutRegistry reg;
    const ShortcutRegistry before = reg;
    const QKeySequence reserved[] = {
        QKeySequence(Qt::Key_Tab), QKeySequence(Qt::Key_Backtab),
        QKeySequence(Qt::SHIFT | Qt::Key_Tab), QKeySequence(Qt::Key_Space),
        QKeySequence(Qt::CTRL | Qt::Key_Space),
    };
    for (const auto& sequence : reserved) {
        assert(reg.Assign(ShortcutAction::ToolAirbrush, 0, sequence).status ==
               ShortcutAssignStatus::Reserved);
    }
    assert(reg.Assign(ShortcutAction::ToolAirbrush, 0, Seq("Ctrl+K, Ctrl+C")).status ==
           ShortcutAssignStatus::InvalidSequence);
    assert(reg == before);
}

// Teste 6 — persistencia: so diferencas; mover uma tecla entre acoes sobrevive ao recarregar.
void TestOverridesRoundTrip() {
    std::cout << "[6] overrides ida e volta (inclusive tecla movida entre acoes)..." << std::endl;
    ShortcutRegistry reg;
    reg.Clear(ShortcutAction::ToolSelectLasso, 0);                       // tira S do Laco
    assert(reg.Assign(ShortcutAction::ToolPen, 1, Seq("S")).Ok());       // ... e da para a Caneta
    assert(reg.Assign(ShortcutAction::FileSave, 0, Seq("Ctrl+Alt+S")).Ok());
    reg.Clear(ShortcutAction::SelectClear, 0);
    const auto records = reg.ToOverrides();
    assert(records.size() == 4);

    ShortcutRegistry loaded;
    loaded.ApplyOverrides(records);
    assert(loaded == reg);
    assert(FindsAction(loaded, "S", ShortcutAction::ToolPen));
    assert(FindsAction(loaded, "L", ShortcutAction::ToolSelectLasso));
    assert(!loaded.Find(Seq("Ctrl+S")).has_value());
    assert(!loaded.Find(Seq("Del")).has_value());

    loaded.ResetToDefaults();
    assert(loaded == ShortcutRegistry());
}

// Teste 7 — registro desconhecido, texto corrompido ou conflitante nao derruba os demais.
void TestOverridesRobustness() {
    std::cout << "[7] overrides invalidos ignorados sem perder os validos..." << std::endl;
    std::vector<ShortcutOverrideRecord> records(4);
    records[0].action_key = "tool.que_nao_existe";
    records[0].keys = {"F2", "", ""};
    records[1].action_key = "tool.airbrush";
    records[1].keys = {"F5", "", ""};
    // Caneta pede F5, que o Aerografo (tambem personalizado) ja pegou: o slot volta ao padrao P.
    records[2].action_key = "tool.pen";
    records[2].keys = {"F5", "F4", ""};
    // Tecla reservada gravada a mao: recusada; o Desfoque fica sem tecla, como no padrao.
    records[3].action_key = "tool.blur";
    records[3].keys = {"Tab", "", ""};

    ShortcutRegistry reg;
    reg.ApplyOverrides(records);
    assert(FindsAction(reg, "F5", ShortcutAction::ToolAirbrush));
    assert(FindsAction(reg, "B", ShortcutAction::ToolBrush));
    assert(FindsAction(reg, "P", ShortcutAction::ToolPen));
    assert(FindsAction(reg, "F4", ShortcutAction::ToolPen));
    assert(!reg.Find(Seq("F2")).has_value());
    assert(reg.ActiveSequences(ShortcutAction::ToolBlur).isEmpty());
}

// Teste 7b — a tecla que a pessoa escolheu ganha do padrao de fabrica de outra acao (uma versao nova
// pode te-la dado a outra), e o padrao que cedeu nao volta ao gravar e reabrir.
void TestCustomKeyBeatsNewDefault() {
    std::cout << "[7b] tecla personalizada ganha de um padrao de fabrica novo..." << std::endl;
    for (const char* key : {"F3", "F9", "Backspace", "Ctrl+0", "Ctrl+="}) {
        const std::vector<ShortcutOverrideRecord> records = {{"tool.airbrush", {key, "", ""}}};
        ShortcutRegistry reg;
        const auto owner = reg.Find(Seq(key));
        assert(owner.has_value());
        const size_t before = static_cast<size_t>(reg.ActiveSequences(*owner).size());
        reg.ApplyOverrides(records);
        assert(FindsAction(reg, key, ShortcutAction::ToolAirbrush));
        assert(static_cast<size_t>(reg.ActiveSequences(*owner).size()) == before - 1);   // so essa tecla sai

        ShortcutRegistry reopened;
        reopened.ApplyOverrides(reg.ToOverrides());
        assert(reopened == reg);
    }
}

// Teste 8 — apendice no settings.bin: v1 intacto, ida e volta, corrompido nao custa o resto.
void TestSettingsFileAppendix() {
    std::cout << "[8] apendice de atalhos no settings.bin (compativel com v1)..." << std::endl;
    TempDirGuard tmp("shortcut_appendix");
    const std::string plain_path = tmp.File("plain.bin");
    const std::string custom_path = tmp.File("custom.bin");

    UserSettings plain;
    plain.autosave_interval_seconds = 77;
    plain.coop_nick = "Sumi";
    assert(UserSettingsIO::Save(plain_path, plain));

    ShortcutRegistry reg;
    assert(reg.Assign(ShortcutAction::ToolPen, 1, Seq("F1")).Ok());
    assert(reg.Assign(ShortcutAction::FileSave, 1, Seq("Ctrl+Alt+S")).Ok());
    UserSettings custom = plain;
    custom.shortcut_overrides = reg.ToOverrides();
    assert(UserSettingsIO::Save(custom_path, custom));

    // Sem personalizacao, nenhum byte novo; com ela, o v1 e prefixo exato (o leitor v1 ignora o
    // resto — e assim que um build anterior a F12 abre este arquivo).
    const auto plain_bytes = ReadAll(plain_path);
    const auto custom_bytes = ReadAll(custom_path);
    assert(custom_bytes.size() > plain_bytes.size());
    assert(std::equal(plain_bytes.begin(), plain_bytes.end(), custom_bytes.begin()));

    UserSettings loaded;
    assert(UserSettingsIO::Load(custom_path, loaded));
    assert(loaded.shortcut_overrides == custom.shortcut_overrides);
    assert(loaded.autosave_interval_seconds == 77);
    ShortcutRegistry reloaded;
    reloaded.ApplyOverrides(loaded.shortcut_overrides);
    assert(reloaded == reg);

    // Arquivo anterior a F12 (sem apendice) abre sem atalhos personalizados.
    UserSettings legacy;
    assert(UserSettingsIO::Load(plain_path, legacy));
    assert(legacy.shortcut_overrides.empty());
    assert(legacy.coop_nick == "Sumi");

    // Apendice corrompido: so os atalhos voltam ao padrao.
    auto corrupt = custom_bytes;
    corrupt.back() ^= 0xFF;
    WriteAll(custom_path, corrupt);
    UserSettings recovered;
    assert(UserSettingsIO::Load(custom_path, recovered));
    assert(recovered.shortcut_overrides.empty());
    assert(recovered.autosave_interval_seconds == 77);
    assert(recovered.coop_nick == "Sumi");
}

// Teste 9 — Sanitize descarta registro grande demais e limita a quantidade.
void TestSanitizeShortcuts() {
    std::cout << "[9] Sanitize limita registros de atalho..." << std::endl;
    UserSettings s;
    ShortcutOverrideRecord ok;
    ok.action_key = "tool.pen";
    ok.keys = {"P", "", ""};
    ShortcutOverrideRecord huge = ok;
    huge.keys[1] = std::string(kMaxShortcutTextBytes + 1, 'A');
    ShortcutOverrideRecord nameless = ok;
    nameless.action_key.clear();
    s.shortcut_overrides = {ok, huge, nameless};
    UserSettingsIO::Sanitize(s);
    assert(s.shortcut_overrides.size() == 1);
    assert(s.shortcut_overrides.front() == ok);

    s.shortcut_overrides.assign(kMaxShortcutOverrides + 5, ok);
    UserSettingsIO::Sanitize(s);
    assert(s.shortcut_overrides.size() == kMaxShortcutOverrides);
}

// Teste 10 — atalhos de pincel e ajuste fino pelas setas (padrões no estilo Photoshop), todos
// editáveis como os demais; [ e ] continuam com o mesmo efeito de quando eram fixos no canvas.
void TestBrushAndNudgeDefaults() {
    std::cout << "[10] atalhos de pincel e setas de ajuste fino..." << std::endl;
    const ShortcutRegistry reg;
    struct Expected {
        const char* key;
        ShortcutAction action;
    };
    const Expected expected[] = {
        {"[", ShortcutAction::BrushSizeDown},       {"]", ShortcutAction::BrushSizeUp},
        {"Shift+{", ShortcutAction::BrushHardnessDown}, {"Shift+[", ShortcutAction::BrushHardnessDown},
        {"Shift+}", ShortcutAction::BrushHardnessUp},   {"Shift+]", ShortcutAction::BrushHardnessUp},
        {"1", ShortcutAction::BrushDensity10},      {"5", ShortcutAction::BrushDensity50},
        {"0", ShortcutAction::BrushDensity100},
        {"Left", ShortcutAction::NudgeLeft},        {"Right", ShortcutAction::NudgeRight},
        {"Up", ShortcutAction::NudgeUp},            {"Down", ShortcutAction::NudgeDown},
        {"Shift+Left", ShortcutAction::NudgeLeftLarge}, {"Shift+Down", ShortcutAction::NudgeDownLarge},
    };
    for (const auto& e : expected) {
        assert(FindsAction(reg, e.key, e.action));
    }
    assert(reg.ActiveSequences(ShortcutAction::BrushDensityUp).isEmpty());   // sem tecla de fábrica

    const auto left = NudgeOfShortcutAction(ShortcutAction::NudgeLeft);
    assert(left && left->dx == -kNudgeStepPx && left->dy == 0);
    const auto down = NudgeOfShortcutAction(ShortcutAction::NudgeDownLarge);
    assert(down && down->dx == 0 && down->dy == kNudgeLargeStepPx);
    assert(!NudgeOfShortcutAction(ShortcutAction::ToolPen));

    constexpr double kEps = 1e-9;
    assert(std::abs(*DensityOfShortcutAction(ShortcutAction::BrushDensity10) - 0.1) < kEps);
    assert(std::abs(*DensityOfShortcutAction(ShortcutAction::BrushDensity70) - 0.7) < kEps);
    assert(std::abs(*DensityOfShortcutAction(ShortcutAction::BrushDensity100) - 1.0) < kEps);
    assert(!DensityOfShortcutAction(ShortcutAction::BrushSizeUp));

    // Editável e persistente como as demais: trocar a seta por outra tecla vai para os overrides.
    ShortcutRegistry edited;
    assert(edited.Assign(ShortcutAction::NudgeLeft, 0, Seq("Alt+Left")).Ok());
    const auto records = edited.ToOverrides();
    ShortcutRegistry loaded;
    loaded.ApplyOverrides(records);
    assert(FindsAction(loaded, "Alt+Left", ShortcutAction::NudgeLeft));
    assert(!loaded.Find(Seq("Left")).has_value());
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    TestDefaultsMatchPreviousBehavior();
    TestDefaultsHaveNoConflicts();
    TestThreeBindsPerAction();
    TestConflictIsRefused();
    TestReservedAndInvalid();
    TestOverridesRoundTrip();
    TestOverridesRobustness();
    TestCustomKeyBeatsNewDefault();
    TestSettingsFileAppendix();
    TestSanitizeShortcuts();
    TestBrushAndNudgeDefaults();

    std::cout << "[PASS] ShortcutRegistry: all 10 checks passed." << std::endl;
    return 0;
}
