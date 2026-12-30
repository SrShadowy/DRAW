#pragma once

#include "user_settings_bucket_io.hpp"
#include "user_settings_palette_io.hpp"
#include "user_settings_guides_io.hpp"
#include "user_settings_shape_io.hpp"
#include "user_settings_export_io.hpp"
#include "user_settings_update_io.hpp"
#include "user_settings_display_io.hpp"
#include "user_settings_gpu_io.hpp"
#include "user_settings_language_io.hpp"
#include "user_settings_linework_io.hpp"
#include "user_settings_rooms_io.hpp"
#include "user_settings_input_io.hpp"
#include "user_settings_color_io.hpp"
#include "user_settings_recent_io.hpp"
#include "user_settings_favorites_io.hpp"
#include "user_settings_strip_io.hpp"
#include "user_settings_startup_io.hpp"
#include "../core/effects/gradient_ramp.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F9a — preferencias do usuario num unico arquivo versionado (settings.bin).
//
// Substitui o QSettings("DRAW", "DrawStudio") usado ate aqui como gaveta de preferencias
// (apelido/ultimo endereco do Coop). Assim como o layout, o arquivo e contrato publico:
// magic + versao + CRC. Bytes extras no FIM da MESMA versao sao ignorados na leitura; um bump de
// versao ainda e recusado inteiro (ver F9 no roadmap — leitura de v(n-1) nao implementada).
inline constexpr char kUserSettingsMagic[8] = {'D', 'R', 'A', 'W', 'U', 'S', 'R', '1'};
inline constexpr uint32_t kUserSettingsVersion = 1;

// Limites de sanidade. Valor fora da faixa e trazido para dentro dela (Save e Load), nunca
// descarta o arquivo inteiro: preferencia corrompida nao pode custar as demais.
inline constexpr uint32_t kAutosaveMinSeconds = 5;
inline constexpr uint32_t kAutosaveMaxSeconds = 86400;
inline constexpr uint32_t kHistoryMinMegabytes = 16;
inline constexpr uint32_t kHistoryMaxMegabytes = 8192;
inline constexpr uint32_t kHistoryMinSteps = 10;
inline constexpr uint32_t kHistoryMaxSteps = 1000;
inline constexpr uint32_t kMaxNickBytes = 64;
inline constexpr uint32_t kMaxAddressBytes = 128;
inline constexpr size_t kMaxUserSettingsFileBytes = 64u * 1024u;

// Padroes de fabrica. Todos nomeados: o dialogo e o carregador leem daqui, nunca de literais.
inline constexpr uint8_t kDefaultAutosaveEnabled = 1;
inline constexpr uint32_t kDefaultAutosaveIntervalSeconds = 180;
inline constexpr uint8_t kDefaultFloatingAlwaysOnTop = 0;
inline constexpr uint32_t kDefaultHistoryMegabytes = 512;
inline constexpr uint32_t kDefaultHistorySteps = 100;

// F12 — atalhos personalizados. Ate 3 combinacoes por acao, todas ativas ao mesmo tempo. So as
// acoes que DIFEREM do padrao de fabrica sao gravadas (apendice versionado, ver
// user_settings_shortcuts_io.hpp); acao ausente = padrao. Textos em QKeySequence::PortableText.
inline constexpr size_t kShortcutSlotsPerAction = 3;
inline constexpr uint32_t kMaxShortcutOverrides = 128;
inline constexpr uint32_t kMaxShortcutTextBytes = 64;

struct ShortcutOverrideRecord {
    std::string action_key;                                   // id estavel ("tool.pen")
    std::array<std::string, kShortcutSlotsPerAction> keys;    // "" = slot vazio

    bool operator==(const ShortcutOverrideRecord&) const = default;
};

struct UserSettings {
    bool autosave_enabled = (kDefaultAutosaveEnabled != 0);
    uint32_t autosave_interval_seconds = kDefaultAutosaveIntervalSeconds;
    uint32_t history_max_megabytes = kDefaultHistoryMegabytes;
    uint32_t history_max_steps = kDefaultHistorySteps;
    // F11/F9c: manter a janela do documento destacado acima da principal.
    bool floating_always_on_top = (kDefaultFloatingAlwaysOnTop != 0);
    // Draw Coop: migrados do QSettings na F9a.
    std::string coop_nick;
    std::string coop_last_address;
    // F12: diferencas em relacao aos atalhos de fabrica.
    std::vector<ShortcutOverrideRecord> shortcut_overrides;
    // F23b: opcoes do balde (apendice proprio, ver user_settings_bucket_io.hpp).
    BucketSettings bucket;
    // F23f: opcoes da varinha (mesmo bloco, magic proprio, depois do do balde). Detecta nas
    // visíveis por padrão; "camada atual" continua sendo uma escolha do painel.
    BucketSettings wand = DefaultWandSettings();
    // F30: cores recentes e paleta extraida de imagem (apendice proprio, no fim).
    PaletteData palette;
    // F26: forma automática (anexo próprio, ver user_settings_shape_io.hpp).
    AutoShapeSettings auto_shape;
    // F37: verificar atualizações ao abrir (anexo próprio, ver user_settings_update_io.hpp).
    UpdateSettings updates;
    // F48: teclas modificadoras e botões da caneta (anexo próprio, ver user_settings_input_io.hpp).
    InputSettings input;
    // F43: formato do seletor de cor (anexo próprio, ver user_settings_color_io.hpp).
    ColorPickerSettings color_picker;
    // F50: arquivos abertos por último (anexo próprio, ver user_settings_recent_io.hpp).
    RecentFilesData recent_files;
    // F42: última escolha do diálogo de exportação (anexo próprio, ver user_settings_export_io.hpp).
    ExportSettings export_options;
    // F34c: atalhos de pincel na barra da esquerda (anexo próprio, ver user_settings_favorites_io.hpp).
    FavoritePresetsData favorites;
    // F34e: ordem única da barra, fixas e atalhos (anexo próprio, ver user_settings_strip_io.hpp).
    ToolStripOrderData strip_order;
    // Exibição: tela do canvas pela placa de vídeo, BETA (anexo próprio, ver user_settings_display_io.hpp).
    DisplaySettings display;
    // Placa de vídeo escolhida para o trabalho de GPU (anexo próprio, ver user_settings_gpu_io.hpp).
    GpuDeviceSettings gpu_device;
    // F40b: ids dos pincéis usados por último (mesmo formato dos arquivos recentes, outro anexo).
    RecentFilesData recent_brushes;
    // F55: degradê em uso e presets da pessoa (anexo próprio, ver gradient_io.hpp).
    GradientLibrary gradients;
    // Idioma da interface (anexo próprio, ver user_settings_language_io.hpp).
    UiLanguage language = UiLanguage::Unset;
    // Servidor das salas online; vazio = o padrão do DRAW (anexo próprio, ver user_settings_rooms_io.hpp).
    std::string coop_room_server;
    // O que abrir ao iniciar (anexo próprio, ver user_settings_startup_io.hpp).
    StartupSettings startup;
    // O que a borracha de Linework apaga (anexo próprio, ver user_settings_linework_io.hpp).
    LineworkEraserSettings linework_eraser;
    // F41h/F41i: réguas, guias e modelos de margem (anexo próprio, ver user_settings_guides_io.hpp).
    SheetGuideSettings sheet_guides;
};

class UserSettingsIO {
public:
    // Grava atômico (settings.bin). Cria o diretorio pai se preciso.
    static bool Save(const std::string& path, const UserSettings& settings);
    // Ausente/corrompido devolve false sem tocar em `out` (quem chama mantém os padrões).
    static bool Load(const std::string& path, UserSettings& out);
    // Coloca os campos numericos nas faixas validas e trunca textos; descarta registros de atalho
    // grandes demais e o excesso acima de kMaxShortcutOverrides. Idempotente.
    static void Sanitize(UserSettings& settings) noexcept;
};

} // namespace Draw
