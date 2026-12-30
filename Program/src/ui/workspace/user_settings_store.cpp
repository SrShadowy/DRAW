#include "user_settings_store.hpp"
#include "../coop/coop_dialogs.hpp"
#include "../../core/base/logger.hpp"
#include "../../io/background_save.hpp"
#include "../../net/coop_protocol.hpp"
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

constexpr char kLegacyNickKey[] = "coop/nick";
constexpr char kLegacyAddressKey[] = "coop/last_address";

QSettings LegacySettings() {
    return QSettings("DRAW", "DrawStudio");
}

} // namespace

UserSettingsStore::UserSettingsStore(QObject* parent)
    : QObject(parent) {
    bucket_save_timer_.setSingleShot(true);
    bucket_save_timer_.setInterval(kBucketSaveDelayMs);
    connect(&bucket_save_timer_, &QTimer::timeout, this, &UserSettingsStore::SaveDelayedFields);
}

UserSettingsStore::~UserSettingsStore() {
    if (bucket_save_timer_.isActive()) {
        bucket_save_timer_.stop();
        SaveDelayedFields();
    }
    BackgroundSave::Shared().Wait();
}

void UserSettingsStore::CopyDelayedFields(const UserSettings& from, UserSettings& to) {
    to.bucket = from.bucket;
    to.wand = from.wand;
    to.palette = from.palette;
    to.color_picker = from.color_picker;
    to.recent_files = from.recent_files;
    to.recent_brushes = from.recent_brushes;   // F40b
    to.export_options = from.export_options;
    to.gradients = from.gradients;   // F55
    to.favorites = from.favorites;   // F34c
    to.strip_order = from.strip_order;   // F34e
    // F25/F40c: só estes; o resto da exibição é do diálogo.
    to.display.mask_tint = from.display.mask_tint;
    to.display.brush_preview = from.display.brush_preview;
}

void UserSettingsStore::SaveDelayedFields() {
    if (path_.isEmpty()) {
        return;
    }
    // Uma cor ou uma opção do balde não pode levar junto o resto da memória desta janela: outra
    // janela aberta pode ter gravado preferências ou o endereço da sala depois que esta leu.
    const std::string path = path_.toStdString();
    BackgroundSave::Shared().Post(path, [path, mine = settings_]() {
        UserSettings on_disk;
        if (UserSettingsIO::Load(path, on_disk)) {
            CopyDelayedFields(mine, on_disk);
            UserSettingsIO::Save(path, on_disk);
        } else {
            UserSettingsIO::Save(path, mine);
        }
    });
}

// Opção de ferramenta: vale na hora e grava depois de uma pausa. Igual à que já está, não faz nada.
template <typename Option>
void UserSettingsStore::UpdateToolOption(Option& current, Option changed, void (*sanitize)(Option&) noexcept) {
    sanitize(changed);
    if (changed == current) {
        return;
    }
    current = changed;
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateBucketOptions(const BucketSettings& options) {
    UpdateToolOption(settings_.bucket, options, &UserSettingsBucketIO::Sanitize);
}

void UserSettingsStore::UpdateLineworkEraser(const LineworkEraserSettings& eraser) {
    UpdateToolOption(settings_.linework_eraser, eraser, &UserSettingsLineworkIO::Sanitize);
}

void UserSettingsStore::UpdateWandOptions(const BucketSettings& options) {
    UpdateToolOption(settings_.wand, options, &UserSettingsBucketIO::Sanitize);
}

void UserSettingsStore::AddRecentColor(Color32 color) {
    if (color.a == 0) {
        return;
    }
    auto& recent = settings_.palette.recent_colors;
    if (!recent.empty() && recent.front() == color) {
        return;
    }
    std::erase(recent, color);
    recent.insert(recent.begin(), color);
    UserSettingsPaletteIO::Sanitize(settings_.palette);
    bucket_save_timer_.start();   // mesmo debounce das demais opcoes de ferramenta
    emit paletteChanged();
}

void UserSettingsStore::ReplaceRecentColor(Color32 old_color, Color32 color) {
    auto& recent = settings_.palette.recent_colors;
    const auto it = std::find(recent.begin(), recent.end(), old_color);
    if (it == recent.end()) {
        AddRecentColor(color);
        return;
    }
    *it = color;
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::RemoveRecentColor(Color32 color) {
    if (std::erase(settings_.palette.recent_colors, color) == 0) {
        return;
    }
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::UpdateColorWheelShape(ColorWheelShape shape) {
    ColorPickerSettings sane = settings_.color_picker;
    sane.wheel_shape = shape;
    UserSettingsColorIO::Sanitize(sane);
    if (sane == settings_.color_picker) {
        return;
    }
    settings_.color_picker = sane;
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateColorLoupe(bool enabled) {
    if (settings_.color_picker.loupe == enabled) {
        return;
    }
    settings_.color_picker.loupe = enabled;
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateExportOptions(const ExportSettings& options) {
    if (options == settings_.export_options) {
        return;
    }
    settings_.export_options = options;
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateGradients(const GradientLibrary& gradients) {
    if (gradients == settings_.gradients) {
        return;
    }
    settings_.gradients = gradients;
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateMaskTint(bool shown) {
    if (shown == settings_.display.mask_tint) {
        return;
    }
    settings_.display.mask_tint = shown;
    bucket_save_timer_.start();
}

void UserSettingsStore::AddRecentBrush(const QString& preset_id) {
    UserSettingsRecentIO::Add(settings_.recent_brushes, preset_id.toStdString());
    bucket_save_timer_.start();
}

void UserSettingsStore::UpdateBrushPreview(bool shown) {
    if (shown == settings_.display.brush_preview) {
        return;
    }
    settings_.display.brush_preview = shown;
    bucket_save_timer_.start();
}

void UserSettingsStore::SetFavoritePresets(const FavoritePresetsData& favorites) {
    FavoritePresetsData sane = favorites;
    UserSettingsFavoritesIO::Sanitize(sane);
    if (sane == settings_.favorites) {
        return;
    }
    settings_.favorites = std::move(sane);
    bucket_save_timer_.start();
}

void UserSettingsStore::SetStripOrder(const ToolStripOrderData& order) {
    ToolStripOrderData sane = order;
    UserSettingsStripIO::Sanitize(sane);
    if (sane == settings_.strip_order) {
        return;
    }
    settings_.strip_order = std::move(sane);
    bucket_save_timer_.start();
}

void UserSettingsStore::AddRecentFile(const QString& path) {
    RecentFilesData updated = settings_.recent_files;
    UserSettingsRecentIO::Add(updated, path.toStdString());
    if (updated == settings_.recent_files) {
        return;
    }
    settings_.recent_files = std::move(updated);
    bucket_save_timer_.start();
    emit recentFilesChanged();
}

void UserSettingsStore::RemoveRecentFile(const QString& path) {
    RecentFilesData updated = settings_.recent_files;
    UserSettingsRecentIO::Remove(updated, path.toStdString());
    if (updated == settings_.recent_files) {
        return;
    }
    settings_.recent_files = std::move(updated);
    bucket_save_timer_.start();
    emit recentFilesChanged();
}

void UserSettingsStore::ClearRecentFiles() {
    if (settings_.recent_files.paths.empty()) {
        return;
    }
    settings_.recent_files.paths.clear();
    bucket_save_timer_.start();
    emit recentFilesChanged();
}

void UserSettingsStore::SetImagePalette(const std::vector<Color32>& palette) {
    PaletteData sane;
    sane.image_palette = palette;
    UserSettingsPaletteIO::Sanitize(sane);
    if (sane.image_palette == settings_.palette.image_palette) {
        return;
    }
    settings_.palette.image_palette = std::move(sane.image_palette);
    bucket_save_timer_.start();
    emit paletteChanged();
}

void UserSettingsStore::UpdatePaletteLibrary(const PaletteLibrary& library) {
    PaletteLibrary sane = library;
    SanitizePaletteLibrary(sane);
    if (sane == palette_library_) {
        return;
    }
    palette_library_ = std::move(sane);
    if (!palettes_path_.isEmpty()) {
        const std::string path = palettes_path_.toStdString();
        BackgroundSave::Shared().Post(path, [path, mine = palette_library_]() {
            if (!PaletteLibraryIO::Save(path, mine)) {
                LOG_WARN("App", "Não foi possível gravar as paletas: {}", path);
            }
        });
    }
    emit paletteChanged();
}

bool UserSettingsStore::Initialize(const QString& data_dir) {
    if (!path_.isEmpty()) {
        return true;   // idempotente: a UI inicializa antes de construir consumidores do estado
    }
    QString dir_path = data_dir;
    if (dir_path.isEmpty()) {
        dir_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    QDir dir(dir_path);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    path_ = dir.filePath(kUserSettingsFileName);

    BackgroundSave::Shared().Wait();   // outra janela pode ter acabado de gravar
    palettes_path_ = dir.filePath(kPaletteLibraryFileName);
    if (!PaletteLibraryIO::Load(palettes_path_.toStdString(), palette_library_)) {
        palette_library_ = PaletteLibrary{};   // ausente ou estragado: nenhuma paleta nomeada
    }
    const bool loaded = UserSettingsIO::Load(path_.toStdString(), settings_);
    if (!loaded) {
        settings_ = UserSettings{};
        MigrateLegacySettings();
    }
    return loaded;
}

void UserSettingsStore::MigrateLegacySettings() {
    // F9a: o apelido/ultimo endereco do Coop viviam no QSettings. Ler uma vez e apagar a chave
    // evita que um settings.bin novo (com o campo vazio de proposito) seja sobrescrito depois.
    QSettings legacy = LegacySettings();
    if (!legacy.contains(kLegacyNickKey) && !legacy.contains(kLegacyAddressKey)) {
        return;
    }
    const QString nick = legacy.value(kLegacyNickKey).toString().trimmed();
    const QString address = legacy.value(kLegacyAddressKey).toString().trimmed();
    legacy.remove(kLegacyNickKey);
    legacy.remove(kLegacyAddressKey);
    legacy.sync();

    if (Coop::IsValidNick(nick.toStdString())) {
        settings_.coop_nick = nick.toStdString();
    }
    if (!address.isEmpty()) {
        settings_.coop_last_address = address.toStdString();
    }
    UserSettingsIO::Sanitize(settings_);
    // Grava em seguida: a partir daqui o QSettings nao e mais fonte de nada.
    SaveNow();
}

void UserSettingsStore::SetSettings(const UserSettings& settings) {
    settings_ = settings;
    UserSettingsIO::Sanitize(settings_);
    SaveNow();
    emit settingsChanged();
}

void UserSettingsStore::UpdateCoopIdentity(const std::string& nick,
                                           const std::optional<std::string>& last_address) {
    ChangeOnDisk([&](UserSettings& on_disk) {
        on_disk.coop_nick = nick;
        if (last_address.has_value()) {
            on_disk.coop_last_address = *last_address;
        }
    });
}

void UserSettingsStore::UpdateCoopRoomServer(const std::string& server) {
    ChangeOnDisk([&](UserSettings& on_disk) { on_disk.coop_room_server = server; });
}

void UserSettingsStore::ChangeOnDisk(const std::function<void(UserSettings&)>& change) {
    // Le do disco antes de gravar: o arquivo pode ter sido atualizado por outra instancia (uma
    // segunda janela identificada no Coop). So os campos do Coop tocados por esta acao mudam.
    BackgroundSave::Shared().Wait();
    UserSettings on_disk;
    if (!UserSettingsIO::Load(path_.toStdString(), on_disk)) {
        on_disk = settings_;
    }
    change(on_disk);
    // O que esta janela guarda com atraso (balde, cores, arquivos recentes...) pode ainda não estar no
    // disco: a memória vale para esses campos, senão a última mudança se perde.
    CopyDelayedFields(settings_, on_disk);
    UserSettingsIO::Sanitize(on_disk);
    settings_ = on_disk;
    SaveNow();
    emit settingsChanged();
}

void UserSettingsStore::ResetToDefaults() {
    const std::string nick = settings_.coop_nick;
    const std::string address = settings_.coop_last_address;
    const std::string room_server = settings_.coop_room_server;
    const UiLanguage language = settings_.language;
    const BucketSettings bucket = settings_.bucket;
    const BucketSettings wand = settings_.wand;
    PaletteData palette = std::move(settings_.palette);
    RecentFilesData recent_files = std::move(settings_.recent_files);
    RecentFilesData recent_brushes = std::move(settings_.recent_brushes);
    FavoritePresetsData favorites = std::move(settings_.favorites);
    ToolStripOrderData strip_order = std::move(settings_.strip_order);
    settings_ = UserSettings{};
    // Opcoes de ferramenta (balde, varinha) ficam como o usuario deixou no painel, e as cores
    // (recentes, paleta da imagem) são dados do usuário, não preferência de fábrica.
    settings_.bucket = bucket;
    settings_.wand = wand;
    settings_.palette = std::move(palette);
    settings_.recent_files = std::move(recent_files);   // F50: histórico do usuário, como as cores
    settings_.recent_brushes = std::move(recent_brushes);   // F40b
    settings_.favorites = std::move(favorites);         // F34c: atalhos do usuário
    settings_.strip_order = std::move(strip_order);     // F34e: a barra como o usuário deixou
    settings_.language = language;   // voltar aos padrões não pode trocar a língua de quem está lendo
    // Identidade do Coop nao e "preferencia de fabrica": preserva o que o usuario digitou.
    settings_.coop_nick = nick;
    settings_.coop_last_address = address;
    settings_.coop_room_server = room_server;
    SaveNow();
    emit settingsChanged();
    emit paletteChanged();
}

void UserSettingsStore::SaveNow() {
    if (path_.isEmpty()) {
        return;
    }
    BackgroundSave::Shared().Wait();   // uma gravação atrasada não pode passar por cima desta
    UserSettingsIO::Save(path_.toStdString(), settings_);
}

} // namespace Draw
