// F9a — UserSettingsStore (settings.bin): round-trip, padroes, sanitizacao, tolerancia a
// corrupcao/truncamento e migracao do QSettings legado (apelido/ultimo endereco do Coop).
#include "../src/io/user_settings_io.hpp"
#include "../src/ui/workspace/user_settings_store.hpp"
#include <QApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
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

// Teste 1 — round-trip completo de todos os campos.
void TestRoundTrip() {
    std::cout << "[1] settings.bin grava e le todos os campos..." << std::endl;
    TempDirGuard tmp("settings_roundtrip");
    const std::string path = tmp.File("settings.bin");

    UserSettings in;
    in.autosave_enabled = false;
    in.autosave_interval_seconds = 45;
    in.history_max_megabytes = 1024;
    in.history_max_steps = 250;
    in.floating_always_on_top = true;
    in.coop_nick = "Sumi";
    in.coop_last_address = "192.168.0.10:47777";
    in.updates.check_on_startup = false;
    in.display.gpu_view = true;
    in.display.gpu_stamp = true;
    in.display.mask_tint = false;
    in.display.brush_preview = false;
    in.gpu_device.device_id = "pci-0000_03_00_0";
    in.recent_brushes.paths = {"builtin_oil", "meu_pincel"};
    in.recent_files.paths = {"/a/desenho.draw"};   // mesmo formato, outro anexo: não se misturam
    in.color_picker.wheel_shape = ColorWheelShape::Disc;
    in.color_picker.loupe = false;
    in.input.use_wintab = true;   // F59: opção de leitura da mesa
    in.input.stroke_queue = false;   // fila do traço pesado desligada (o padrão é ligada)
    in.language = UiLanguage::English;
    in.coop_room_server = "salas.exemplo.com";
    in.startup.open = StartupOpenMode::LastWork;
    in.linework_eraser = {LineworkEraserMode::UnderCursor, 35};
    in.gradients.presets.push_back(in.gradients.active);   // o idioma fica depois deste bloco
    in.input.stroke_worker = true;   // pincelada em segundo plano (experimental; o padrão é desligada)
    assert(UserSettingsIO::Save(path, in));

    UserSettings out;
    assert(UserSettingsIO::Load(path, out));
    assert(out.autosave_enabled == in.autosave_enabled);
    assert(out.autosave_interval_seconds == in.autosave_interval_seconds);
    assert(out.history_max_megabytes == in.history_max_megabytes);
    assert(out.history_max_steps == in.history_max_steps);
    assert(out.floating_always_on_top == in.floating_always_on_top);
    assert(out.coop_nick == in.coop_nick);
    assert(out.coop_last_address == in.coop_last_address);
    assert(out.updates.check_on_startup == in.updates.check_on_startup);
    assert(out.display.gpu_view == in.display.gpu_view);
    assert(out.display.gpu_stamp == in.display.gpu_stamp);
    assert(out.display.mask_tint == in.display.mask_tint);
    assert(out.display.brush_preview == in.display.brush_preview);
    assert(out.gpu_device.device_id == in.gpu_device.device_id);
    assert(out.recent_brushes == in.recent_brushes && out.recent_files == in.recent_files);
    assert(out.color_picker == in.color_picker);
    assert(out.input.use_wintab == in.input.use_wintab);
    assert(out.input.stroke_queue == in.input.stroke_queue);
    assert(out.input.stroke_worker == in.input.stroke_worker);
    assert(out.language == in.language);
    assert(out.coop_room_server == in.coop_room_server);
    assert(out.startup.open == StartupOpenMode::LastWork);
    assert(out.linework_eraser == in.linework_eraser);
    assert(out.gradients == in.gradients);

    // Sem degradê guardado, o bloco dele não existe e o idioma ainda é achado.
    in.gradients = GradientLibrary{};
    assert(UserSettingsIO::Save(path, in));
    UserSettings alone;
    assert(UserSettingsIO::Load(path, alone));
    assert(alone.language == UiLanguage::English);

    // A borracha de Linework é o último bloco: estragado, volta ao padrão e o resto continua.
    std::vector<uint8_t> bytes = ReadAll(path);
    bytes[bytes.size() - 5] ^= 0xFF;
    WriteAll(path, bytes);
    UserSettings damaged;
    assert(UserSettingsIO::Load(path, damaged));
    assert(damaged.linework_eraser == LineworkEraserSettings{} && damaged.startup.open == StartupOpenMode::LastWork);
}

// Teste 2 — arquivo ausente => padroes de fabrica (Load false, sem tocar no out).
void TestDefaultsWhenMissing() {
    std::cout << "[2] arquivo ausente mantem os padroes de fabrica..." << std::endl;
    TempDirGuard tmp("settings_missing");
    UserSettings out;
    out.history_max_megabytes = 1;   // sentinela: Load nao pode mexer
    assert(!UserSettingsIO::Load(tmp.File("nope.bin"), out));
    assert(out.history_max_megabytes == 1);

    const UserSettings defaults;
    assert(defaults.autosave_enabled == (kDefaultAutosaveEnabled != 0));
    assert(defaults.autosave_interval_seconds == kDefaultAutosaveIntervalSeconds);
    assert(defaults.history_max_megabytes == kDefaultHistoryMegabytes);
    assert(defaults.history_max_steps == kDefaultHistorySteps);
    assert(defaults.floating_always_on_top == (kDefaultFloatingAlwaysOnTop != 0));
    assert(defaults.updates.check_on_startup == (kDefaultCheckUpdatesOnStartup != 0));
    assert(defaults.display.gpu_view == (kDefaultGpuView != 0));
    assert(defaults.display.gpu_stamp == (kDefaultGpuStamp != 0));
    assert(defaults.gpu_device.device_id.empty());
    assert(defaults.color_picker.wheel_shape == kDefaultColorWheelShape);
    assert(defaults.color_picker.loupe);
    assert(defaults.language == UiLanguage::Unset);
    assert(defaults.startup.open == kDefaultStartupOpenMode);
}

// Teste 3 — Sanitize traz para a faixa (nao descarta o arquivo) e trunca textos.
void TestSanitizeRanges() {
    std::cout << "[3] Sanitize limita faixas e trunca apelido/endereco..." << std::endl;
    UserSettings s;
    s.autosave_interval_seconds = 1;
    s.history_max_megabytes = 999999;
    s.history_max_steps = 1;
    s.coop_nick = std::string(kMaxNickBytes + 40, 'n');
    s.coop_last_address = std::string(kMaxAddressBytes + 40, 'a');
    UserSettingsIO::Sanitize(s);
    assert(s.autosave_interval_seconds == kAutosaveMinSeconds);
    assert(s.history_max_megabytes == kHistoryMaxMegabytes);
    assert(s.history_max_steps == kHistoryMinSteps);
    assert(s.coop_nick.size() == kMaxNickBytes);
    assert(s.coop_last_address.size() == kMaxAddressBytes);

    TempDirGuard tmp("settings_sanitize");
    const std::string path = tmp.File("settings.bin");
    UserSettings dirty;
    dirty.autosave_interval_seconds = 100000;
    dirty.history_max_megabytes = 5;
    assert(UserSettingsIO::Save(path, dirty));
    UserSettings loaded;
    assert(UserSettingsIO::Load(path, loaded));
    assert(loaded.autosave_interval_seconds == kAutosaveMaxSeconds);
    assert(loaded.history_max_megabytes == kHistoryMinMegabytes);
}

// Teste 4 — CRC corrompido e arquivo truncado sao recusados, sem derrubar.
void TestCorruptionAndTruncation() {
    std::cout << "[4] CRC corrompido e truncamento sao recusados..." << std::endl;
    TempDirGuard tmp("settings_corrupt");
    const std::string path = tmp.File("settings.bin");

    UserSettings in;
    in.coop_nick = "Kira";
    in.coop_last_address = "10.0.0.2:1234";
    assert(UserSettingsIO::Save(path, in));

    auto bytes = ReadAll(path);
    assert(bytes.size() > sizeof(uint32_t) + 8);
    bytes[bytes.size() - 1] ^= 0x5A;   // estraga o ultimo byte do CRC
    WriteAll(path, bytes);
    UserSettings out;
    assert(!UserSettingsIO::Load(path, out));

    // Regrava valido e trunca no meio do cabecalho: recusa sem ler lixo.
    assert(UserSettingsIO::Save(path, in));
    bytes = ReadAll(path);
    bytes.resize(sizeof(uint32_t) + 4);
    WriteAll(path, bytes);
    assert(!UserSettingsIO::Load(path, out));

    // Magic errado.
    UserSettingsIO::Save(path, in);
    bytes = ReadAll(path);
    bytes[0] = 'X';
    WriteAll(path, bytes);
    assert(!UserSettingsIO::Load(path, out));
}

// Teste 5 — o store Qt: Initialize, SetSettings (grava + sinal), ResetToDefaults preserva Coop.
void TestStoreBehaviour() {
    std::cout << "[5] UserSettingsStore grava, emite sinal e preserva identidade Coop..." << std::endl;
    TempDirGuard tmp("settings_store");
    const QString dir = QString::fromStdString(tmp.dir.string());

    {
        UserSettingsStore store;
        assert(!store.Initialize(dir));   // primeira execucao: nada em disco
        int signal_count = 0;
        QObject::connect(&store, &UserSettingsStore::settingsChanged, [&signal_count]() { ++signal_count; });

        UserSettings s = store.Settings();
        s.history_max_megabytes = 256;
        s.autosave_interval_seconds = 30;
        s.coop_nick = "Aya";
        store.SetSettings(s);
        assert(signal_count == 1);
    }
    {
        UserSettingsStore reopened;
        assert(reopened.Initialize(dir));   // leu do disco
        assert(reopened.Settings().history_max_megabytes == 256);
        assert(reopened.Settings().autosave_interval_seconds == 30);
        assert(reopened.Settings().coop_nick == "Aya");

        reopened.ResetToDefaults();
        assert(reopened.Settings().history_max_megabytes == kDefaultHistoryMegabytes);
        assert(reopened.Settings().coop_nick == "Aya");   // identidade nao e "padrao de fabrica"
    }
}

// Teste 6 — migracao do QSettings legado: le uma vez, apaga a chave, next start nao regride.
void TestLegacyMigration() {
    std::cout << "[6] migra coop/nick e coop/last_address do QSettings..." << std::endl;
    TempDirGuard tmp("settings_legacy");
    const QString dir = QString::fromStdString(tmp.dir.string());

    {
        QSettings legacy("DRAW", "DrawStudio");
        legacy.setValue("coop/nick", "Legado");
        legacy.setValue("coop/last_address", "127.0.0.1:5000");
        legacy.sync();
    }
    {
        UserSettingsStore store;
        assert(!store.Initialize(dir));   // sem settings.bin -> migra
        assert(store.Settings().coop_nick == "Legado");
        assert(store.Settings().coop_last_address == "127.0.0.1:5000");
    }
    {
        QSettings legacy("DRAW", "DrawStudio");
        assert(!legacy.contains("coop/nick"));   // chave apagada apos migrar
        assert(!legacy.contains("coop/last_address"));
    }
    {
        // Um settings.bin valido (com nick vazio de proposito) nao e sobrescrito pelo legado.
        UserSettingsStore store;
        store.Initialize(dir);
        assert(store.Settings().coop_nick == "Legado");
    }
}

// Teste 7 — UpdateCoopIdentity mescla com o disco: nao apaga preferencias gravadas por outra
// instancia, e sem endereco nao zera o ultimo endereco (criar sala != entrar em sala).
void TestCoopIdentityMerge() {
    std::cout << "[7] UpdateCoopIdentity mescla com o disco..." << std::endl;
    TempDirGuard tmp("settings_coop_merge");
    const QString dir = QString::fromStdString(tmp.dir.string());

    {
        UserSettingsStore first;
        first.Initialize(dir);
        UserSettings s = first.Settings();
        s.history_max_megabytes = 777;
        s.autosave_interval_seconds = 90;
        first.SetSettings(s);
    }
    {
        // Segunda "instancia": so ajusta o apelido, sem endereco.
        UserSettingsStore second;
        second.Initialize(dir);
        second.UpdateCoopIdentity("Kira", std::nullopt);
    }
    {
        UserSettingsStore reopened;
        assert(reopened.Initialize(dir));
        assert(reopened.Settings().history_max_megabytes == 777);   // preservado
        assert(reopened.Settings().autosave_interval_seconds == 90);
        assert(reopened.Settings().coop_nick == "Kira");
        assert(reopened.Settings().coop_last_address.empty());      // ainda nao havia endereco

        reopened.UpdateCoopIdentity("Kira", std::string("10.0.0.5:47777"));
        reopened.UpdateCoopIdentity("Kira", std::nullopt);          // criar sala: nao apaga
        assert(reopened.Settings().coop_last_address == "10.0.0.5:47777");

        // F66: o servidor das salas também mescla, e restaurar padrões não o apaga.
        reopened.UpdateCoopRoomServer("http://203.0.113.5:10000");
        reopened.ResetToDefaults();
        UserSettingsStore again;
        assert(again.Initialize(dir) && again.Settings().coop_nick == "Kira");
        assert(again.Settings().coop_room_server == "http://203.0.113.5:10000");
        again.UpdateCoopRoomServer({});
        assert(again.Settings().coop_room_server.empty());
    }
}

// Teste 8 — duas janelas abertas: a gravação atrasada (cor recente, balde) de uma não desfaz o que a
// outra gravou depois que a primeira leu o arquivo.
void TestDelayedSaveKeepsOtherWindow() {
    std::cout << "[8] gravar uma cor não apaga o que outra janela gravou..." << std::endl;
    TempDirGuard tmp("settings_two_windows");
    const QString dir = QString::fromStdString(tmp.dir.string());
    {
        UserSettingsStore first;
        first.Initialize(dir);
        first.SetSettings(first.Settings());   // o arquivo passa a existir
        UserSettingsStore second;
        second.Initialize(dir);

        second.UpdateCoopIdentity("Bia", std::string("10.0.0.7:47777"));
        UserSettings changed = second.Settings();
        changed.history_max_megabytes = 640;
        second.SetSettings(changed);
        first.AddRecentColor(Color32(10, 20, 30, 255));   // grava com atraso; aqui, ao destruir
    }
    UserSettingsStore reopened;
    assert(reopened.Initialize(dir));
    assert(reopened.Settings().coop_nick == "Bia" && reopened.Settings().coop_last_address == "10.0.0.7:47777");
    assert(reopened.Settings().history_max_megabytes == 640);
    assert(reopened.Settings().palette.recent_colors.size() == 1);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestRoundTrip();
    TestDefaultsWhenMissing();
    TestSanitizeRanges();
    TestCorruptionAndTruncation();
    TestStoreBehaviour();
    TestLegacyMigration();
    TestCoopIdentityMerge();
    TestDelayedSaveKeepsOtherWindow();

    std::cout << "[PASS] UserSettings: all 8 checks passed." << std::endl;
    return 0;
}
