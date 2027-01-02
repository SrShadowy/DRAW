#include "user_settings_io.hpp"
#include "user_settings_shortcuts_io.hpp"
#include "user_settings_bucket_io.hpp"
#include "user_settings_pressure_io.hpp"
#include "gradient_io.hpp"
#include "user_settings_export_document_io.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>
#include <vector>

namespace Draw {

namespace {

// v1 congelado a partir do dia em que foi criado; campo novo entra no FIM com bump de versao.
struct UserSettingsHeaderV1 {
    char magic[8]{};
    uint32_t version = kUserSettingsVersion;
    uint8_t autosave_enabled = kDefaultAutosaveEnabled;
    uint8_t floating_always_on_top = kDefaultFloatingAlwaysOnTop;
    uint16_t reserved = 0;
    uint32_t autosave_interval_seconds = kDefaultAutosaveIntervalSeconds;
    uint32_t history_max_megabytes = kDefaultHistoryMegabytes;
    uint32_t history_max_steps = kDefaultHistorySteps;
    // Dois blobs: apelido e ultimo endereco do Coop.
    uint32_t nick_len = 0;
    uint32_t address_len = 0;
    uint32_t payload_crc32 = 0;
};

static_assert(std::is_trivially_copyable_v<UserSettingsHeaderV1>);

bool IsSaneShortcutRecord(const ShortcutOverrideRecord& record) noexcept {
    if (record.action_key.empty() || record.action_key.size() > kMaxShortcutTextBytes) {
        return false;
    }
    return std::all_of(record.keys.begin(), record.keys.end(), [](const std::string& key) {
        return key.size() <= kMaxShortcutTextBytes;
    });
}

} // namespace

void UserSettingsIO::Sanitize(UserSettings& s) noexcept {
    s.autosave_interval_seconds = std::clamp(s.autosave_interval_seconds,
                                             kAutosaveMinSeconds, kAutosaveMaxSeconds);
    s.history_max_megabytes = std::clamp(s.history_max_megabytes,
                                         kHistoryMinMegabytes, kHistoryMaxMegabytes);
    s.history_max_steps = std::clamp(s.history_max_steps, kHistoryMinSteps, kHistoryMaxSteps);
    if (s.coop_nick.size() > kMaxNickBytes) {
        s.coop_nick.resize(kMaxNickBytes);
    }
    if (s.coop_last_address.size() > kMaxAddressBytes) {
        s.coop_last_address.resize(kMaxAddressBytes);
    }
    if (s.coop_room_server.size() > kMaxRoomServerBytes) {
        s.coop_room_server.clear();   // endereço cortado apontaria para outro lugar
    }
    if (static_cast<uint8_t>(s.startup.open) >= kStartupOpenModeCount) {
        s.startup.open = kDefaultStartupOpenMode;
    }
    std::erase_if(s.shortcut_overrides, [](const ShortcutOverrideRecord& record) {
        return !IsSaneShortcutRecord(record);
    });
    if (s.shortcut_overrides.size() > kMaxShortcutOverrides) {
        s.shortcut_overrides.resize(kMaxShortcutOverrides);
    }
    UserSettingsBucketIO::Sanitize(s.bucket);
    UserSettingsBucketIO::Sanitize(s.wand);
    UserSettingsPaletteIO::Sanitize(s.palette);
    UserSettingsShapeIO::Sanitize(s.auto_shape);
    UserSettingsLineworkIO::Sanitize(s.linework_eraser);
    UserSettingsGuidesIO::Sanitize(s.sheet_guides);      // F41h/F41i
    if (!IsValidInputSettings(s.input)) {
        std::vector<CurvePoint> curve = std::move(s.input.pressure_curve);   // anexo próprio (F49)
        s.input = InputSettings{};   // F48: tabela com conflito não chega ao canvas
        s.input.pressure_curve = std::move(curve);
    }
    if (!IsValidPressureCurve(s.input.pressure_curve)) {
        s.input.pressure_curve = DefaultPressureCurve();   // F49
    }
    UserSettingsColorIO::Sanitize(s.color_picker);
    UserSettingsRecentIO::Sanitize(s.recent_files);
    UserSettingsRecentIO::Sanitize(s.recent_brushes);    // F40b
    UserSettingsFavoritesIO::Sanitize(s.favorites);      // F34c
    UserSettingsStripIO::Sanitize(s.strip_order);        // F34e
    SanitizeGradients(s.gradients);                      // F55
}

bool UserSettingsIO::Save(const std::string& path, const UserSettings& settings) {
    UserSettings sane = settings;
    Sanitize(sane);

    std::filesystem::path fs_path(path);
    if (fs_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(fs_path.parent_path(), ec);
    }

    UserSettingsHeaderV1 hdr{};
    std::memcpy(hdr.magic, kUserSettingsMagic, sizeof(kUserSettingsMagic));
    hdr.version = kUserSettingsVersion;
    hdr.autosave_enabled = sane.autosave_enabled ? 1 : 0;
    hdr.floating_always_on_top = sane.floating_always_on_top ? 1 : 0;
    hdr.autosave_interval_seconds = sane.autosave_interval_seconds;
    hdr.history_max_megabytes = sane.history_max_megabytes;
    hdr.history_max_steps = sane.history_max_steps;
    hdr.nick_len = static_cast<uint32_t>(sane.coop_nick.size());
    hdr.address_len = static_cast<uint32_t>(sane.coop_last_address.size());

    uint32_t crc = UpdateCrc32(&hdr, offsetof(UserSettingsHeaderV1, payload_crc32));
    if (!sane.coop_nick.empty()) {
        crc = UpdateCrc32(sane.coop_nick.data(), sane.coop_nick.size(), crc);
    }
    if (!sane.coop_last_address.empty()) {
        crc = UpdateCrc32(sane.coop_last_address.data(), sane.coop_last_address.size(), crc);
    }
    hdr.payload_crc32 = ~crc;

    AtomicFileWriter writer(path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    if (!sane.coop_nick.empty()) {
        writer.Stream().write(sane.coop_nick.data(),
                              static_cast<std::streamsize>(sane.coop_nick.size()));
    }
    if (!sane.coop_last_address.empty()) {
        writer.Stream().write(sane.coop_last_address.data(),
                              static_cast<std::streamsize>(sane.coop_last_address.size()));
    }
    // F12: apendice depois do payload v1 (o leitor v1 ignora bytes extras).
    UserSettingsShortcutsIO::Write(writer.Stream(), sane.shortcut_overrides);
    // F23b: depois do de atalhos (nenhum dos dois leitores anteriores olha alem do proprio bloco).
    UserSettingsBucketIO::Write(writer.Stream(), sane.bucket);
    UserSettingsBucketIO::Write(writer.Stream(), sane.wand, kWandChunkMagic,
                                DefaultWandSettings());   // F23f
    UserSettingsPaletteIO::Write(writer.Stream(), sane.palette);               // F30
    UserSettingsShapeIO::Write(writer.Stream(), sane.auto_shape);              // F26
    UserSettingsUpdateIO::Write(writer.Stream(), sane.updates);                // F37
    UserSettingsInputIO::Write(writer.Stream(), sane.input);                   // F48
    UserSettingsColorIO::Write(writer.Stream(), sane.color_picker);            // F43
    UserSettingsRecentIO::Write(writer.Stream(), sane.recent_files);           // F50
    UserSettingsPressureIO::Write(writer.Stream(), sane.input.pressure_curve); // F49
    UserSettingsExportIO::Write(writer.Stream(), sane.export_options);         // F42
    UserSettingsFavoritesIO::Write(writer.Stream(), sane.favorites);          // F34c
    UserSettingsStripIO::Write(writer.Stream(), sane.strip_order);           // F34e
    UserSettingsDisplayIO::Write(writer.Stream(), sane.display);             // tela pela placa (BETA)
    UserSettingsGpuIO::Write(writer.Stream(), sane.gpu_device);                // placa escolhida
    UserSettingsRecentIO::Write(writer.Stream(), sane.recent_brushes, kRecentBrushesChunkMagic);   // F40b
    UserSettingsExportIO::WriteExtras(writer.Stream(), sane.export_options);   // F42f
    if (sane.gradients != GradientLibrary{}) {                                 // F55
        std::vector<uint8_t> gradients;
        GradientIO::Append(gradients, sane.gradients);
        writer.Stream().write(reinterpret_cast<const char*>(gradients.data()),
                              static_cast<std::streamsize>(gradients.size()));
    }
    UserSettingsLanguageIO::Write(writer.Stream(), sane.language);
    UserSettingsRoomsIO::Write(writer.Stream(), sane.coop_room_server);        // F66
    UserSettingsStartupIO::Write(writer.Stream(), sane.startup);               // tela inicial
    UserSettingsLineworkIO::Write(writer.Stream(), sane.linework_eraser);
    UserSettingsGuidesIO::Write(writer.Stream(), sane.sheet_guides);           // F41h/F41i
    UserSettingsExportDocumentIO::Write(writer.Stream(), sane.export_options); // página do PDF, bits do PSD
    return writer.Commit() == Status::Success;
}

bool UserSettingsIO::Load(const std::string& path, UserSettings& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (bytes.size() < sizeof(UserSettingsHeaderV1) || bytes.size() > kMaxUserSettingsFileBytes) {
        return false;
    }

    UserSettingsHeaderV1 hdr{};
    std::memcpy(&hdr, bytes.data(), sizeof(hdr));
    if (std::memcmp(hdr.magic, kUserSettingsMagic, sizeof(kUserSettingsMagic)) != 0) {
        return false;
    }
    if (hdr.version != kUserSettingsVersion) {
        return false;
    }
    if (hdr.nick_len > kMaxNickBytes || hdr.address_len > kMaxAddressBytes) {
        return false;
    }

    const size_t expected = sizeof(hdr) + hdr.nick_len + hdr.address_len;
    if (bytes.size() < expected) {
        return false;
    }

    uint32_t crc = UpdateCrc32(&hdr, offsetof(UserSettingsHeaderV1, payload_crc32));
    size_t cursor = sizeof(hdr);
    std::string nick;
    if (hdr.nick_len > 0) {
        nick.assign(reinterpret_cast<const char*>(bytes.data() + cursor), hdr.nick_len);
        cursor += hdr.nick_len;
        crc = UpdateCrc32(nick.data(), nick.size(), crc);
    }
    std::string address;
    if (hdr.address_len > 0) {
        address.assign(reinterpret_cast<const char*>(bytes.data() + cursor), hdr.address_len);
        crc = UpdateCrc32(address.data(), address.size(), crc);
    }
    if ((~crc) != hdr.payload_crc32) {
        return false;
    }

    UserSettings s;
    s.autosave_enabled = hdr.autosave_enabled != 0;
    s.floating_always_on_top = hdr.floating_always_on_top != 0;
    s.autosave_interval_seconds = hdr.autosave_interval_seconds;
    s.history_max_megabytes = hdr.history_max_megabytes;
    s.history_max_steps = hdr.history_max_steps;
    s.coop_nick = std::move(nick);
    s.coop_last_address = std::move(address);
    // F12: apendice opcional. Ausente ou corrompido = atalhos de fabrica, sem perder o resto.
    UserSettingsShortcutsIO::Read(bytes.data() + expected, bytes.size() - expected,
                                  s.shortcut_overrides);
    // F23b: apendice do balde logo depois do de atalhos (ou do payload, sem atalhos).
    const size_t bucket_at = expected + UserSettingsShortcutsIO::ChunkBytes(bytes.data() + expected,
                                                                            bytes.size() - expected);
    UserSettingsBucketIO::Read(bytes.data() + bucket_at, bytes.size() - bucket_at, s.bucket);
    // F23f: varinha logo depois do balde (ou no lugar dele, se o balde estiver no padrão).
    const size_t wand_at = bucket_at + UserSettingsBucketIO::ChunkBytes(bytes.data() + bucket_at,
                                                                       bytes.size() - bucket_at, kBucketChunkMagic);
    UserSettingsBucketIO::Read(bytes.data() + wand_at, bytes.size() - wand_at, s.wand, kWandChunkMagic);
    // F30: apendice final. Ausente/corrompido mantem as listas vazias, sem perder o resto.
    const size_t palette_at = wand_at + UserSettingsBucketIO::ChunkBytes(bytes.data() + wand_at,
                                                                        bytes.size() - wand_at,
                                                                        kWandChunkMagic);
    UserSettingsPaletteIO::Read(bytes.data() + palette_at, bytes.size() - palette_at, s.palette);
    // F26: depois da paleta. Ausente/corrompido = padrão.
    const size_t shape_at = palette_at + UserSettingsPaletteIO::ChunkBytes(bytes.data() + palette_at,
                                                                          bytes.size() - palette_at);
    UserSettingsShapeIO::Read(bytes.data() + shape_at, bytes.size() - shape_at, s.auto_shape);
    // F37: depois da forma automática. Ausente/corrompido = checar ao abrir (padrão).
    const size_t update_at = shape_at + UserSettingsShapeIO::ChunkBytes(bytes.data() + shape_at,
                                                                        bytes.size() - shape_at);
    UserSettingsUpdateIO::Read(bytes.data() + update_at, bytes.size() - update_at, s.updates);
    // F48: depois da atualização. Ausente/corrompido/inválido = modificadoras e caneta de fábrica.
    const size_t input_at = update_at + UserSettingsUpdateIO::ChunkBytes(bytes.data() + update_at,
                                                                         bytes.size() - update_at);
    UserSettingsInputIO::Read(bytes.data() + input_at, bytes.size() - input_at, s.input);
    // F43: depois da entrada. Ausente/corrompido = formato padrão do seletor de cor.
    const size_t color_at = input_at + UserSettingsInputIO::ChunkBytes(bytes.data() + input_at,
                                                                       bytes.size() - input_at);
    UserSettingsColorIO::Read(bytes.data() + color_at, bytes.size() - color_at, s.color_picker);
    // F50: depois do seletor de cor. Ausente/corrompido = lista de recentes vazia.
    const size_t recent_at = color_at + UserSettingsColorIO::ChunkBytes(bytes.data() + color_at,
                                                                        bytes.size() - color_at);
    UserSettingsRecentIO::Read(bytes.data() + recent_at, bytes.size() - recent_at, s.recent_files);
    // F49: depois dos recentes. Ausente/corrompido/inválido = curva de pressão de fábrica.
    const size_t pressure_at = recent_at + UserSettingsRecentIO::ChunkBytes(bytes.data() + recent_at,
                                                                            bytes.size() - recent_at);
    UserSettingsPressureIO::Read(bytes.data() + pressure_at, bytes.size() - pressure_at,
                                 s.input.pressure_curve);
    // F42: depois da curva de pressão. Ausente/corrompido = exportação de fábrica.
    const size_t export_at = pressure_at + UserSettingsPressureIO::ChunkBytes(bytes.data() + pressure_at,
                                                                              bytes.size() - pressure_at);
    UserSettingsExportIO::Read(bytes.data() + export_at, bytes.size() - export_at, s.export_options);
    // F34c: depois da exportação. Ausente/corrompido = nenhum favorito.
    const size_t favorites_at = export_at + UserSettingsExportIO::ChunkBytes(bytes.data() + export_at,
                                                                             bytes.size() - export_at);
    UserSettingsFavoritesIO::Read(bytes.data() + favorites_at, bytes.size() - favorites_at, s.favorites);
    // F34e: depois dos favoritos. Ausente/corrompido = ordem de fábrica com os favoritos no fim.
    const size_t strip_at = favorites_at + UserSettingsFavoritesIO::ChunkBytes(
                                                bytes.data() + favorites_at,
                                                bytes.size() - favorites_at);
    UserSettingsStripIO::Read(bytes.data() + strip_at, bytes.size() - strip_at, s.strip_order);
    // Exibição: depois da ordem da barra. Ausente/corrompido = tela pelo caminho de sempre.
    const size_t display_at = strip_at + UserSettingsStripIO::ChunkBytes(bytes.data() + strip_at,
                                                                         bytes.size() - strip_at);
    UserSettingsDisplayIO::Read(bytes.data() + display_at, bytes.size() - display_at, s.display);
    // Placa escolhida: depois do de exibição. Ausente/corrompido = automática.
    const size_t gpu_device_at = display_at + UserSettingsDisplayIO::ChunkBytes(bytes.data() + display_at,
                                                                                bytes.size() - display_at);
    UserSettingsGpuIO::Read(bytes.data() + gpu_device_at, bytes.size() - gpu_device_at, s.gpu_device);
    // F40b: depois da placa. Ausente/corrompido = nenhum pincel recente.
    const size_t brushes_at = gpu_device_at + UserSettingsGpuIO::ChunkBytes(bytes.data() + gpu_device_at,
                                                                            bytes.size() - gpu_device_at);
    UserSettingsRecentIO::Read(bytes.data() + brushes_at, bytes.size() - brushes_at, s.recent_brushes,
                               kRecentBrushesChunkMagic);
    // F42f: depois dos pincéis recentes. Ausente/corrompido = 100%, qualidade padrão e sem pasta.
    const size_t extras_at = brushes_at + UserSettingsRecentIO::ChunkBytes(bytes.data() + brushes_at,
                                                                          bytes.size() - brushes_at,
                                                                          kRecentBrushesChunkMagic);
    UserSettingsExportIO::ReadExtras(bytes.data() + extras_at, bytes.size() - extras_at, s.export_options);
    // F55: depois dele. Ausente/corrompido = degradê de sempre e nenhum preset.
    const size_t gradients_at = extras_at + UserSettingsExportIO::ExtrasBytes(bytes.data() + extras_at,
                                                                              bytes.size() - extras_at);
    if (!GradientIO::Read(bytes.data() + gradients_at, bytes.size() - gradients_at, s.gradients)) {
        s.gradients = GradientLibrary{};
    }
    // Idioma: depois dos degradês. Ausente/corrompido = sem escolha.
    const size_t language_at = gradients_at + GradientIO::ChunkBytes(bytes.data() + gradients_at,
                                                                     bytes.size() - gradients_at);
    UserSettingsLanguageIO::Read(bytes.data() + language_at, bytes.size() - language_at, s.language);
    // F66: depois do idioma. Ausente/corrompido = servidor padrão.
    const size_t rooms_at = language_at + UserSettingsLanguageIO::ChunkBytes(bytes.data() + language_at,
                                                                             bytes.size() - language_at);
    UserSettingsRoomsIO::Read(bytes.data() + rooms_at, bytes.size() - rooms_at, s.coop_room_server);
    // Tela inicial: depois do servidor das salas. Ausente/corrompido = canvas padrão.
    const size_t startup_at = rooms_at + UserSettingsRoomsIO::ChunkBytes(bytes.data() + rooms_at,
                                                                        bytes.size() - rooms_at);
    UserSettingsStartupIO::Read(bytes.data() + startup_at, bytes.size() - startup_at, s.startup);
    // Borracha de Linework: depois da tela inicial. Ausente/corrompido = o traço inteiro.
    const size_t eraser_at = startup_at + UserSettingsStartupIO::ChunkBytes(bytes.data() + startup_at,
                                                                            bytes.size() - startup_at);
    UserSettingsLineworkIO::Read(bytes.data() + eraser_at, bytes.size() - eraser_at, s.linework_eraser);
    // F41h/F41i: depois da borracha. Ausente/corrompido = sem réguas, guias à mostra e encaixando.
    const size_t guides_at = eraser_at + UserSettingsLineworkIO::ChunkBytes(bytes.data() + eraser_at,
                                                                            bytes.size() - eraser_at);
    UserSettingsGuidesIO::Read(bytes.data() + guides_at, bytes.size() - guides_at, s.sheet_guides);
    const size_t document_at = guides_at + UserSettingsGuidesIO::ChunkBytes(bytes.data() + guides_at,
                                                                            bytes.size() - guides_at);
    UserSettingsExportDocumentIO::Read(bytes.data() + document_at, bytes.size() - document_at, s.export_options);
    Sanitize(s);
    out = std::move(s);
    return true;
}

} // namespace Draw
