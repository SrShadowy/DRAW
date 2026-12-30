#pragma once

#include "../../io/palette_library.hpp"
#include "../../io/user_settings_io.hpp"
#include <QObject>
#include <QTimer>
#include <QString>
#include <functional>
#include <optional>

namespace Draw {

inline constexpr char kUserSettingsFileName[] = "settings.bin";
inline constexpr char kPaletteLibraryFileName[] = "palettes.bin";   // F40d
inline constexpr int kBucketSaveDelayMs = 400;

// F9a — ponte Qt entre o arquivo `settings.bin` (C++ puro, `io/user_settings_io`) e o resto da UI.
// Guarda as preferencias em memoria e grava atomicamente a cada mudanca; nunca deixa a UI falar
// com o disco diretamente (um unico ponto de escrita, como o WorkspaceLayoutStore faz com o layout).
class UserSettingsStore : public QObject {
    Q_OBJECT

public:
    explicit UserSettingsStore(QObject* parent = nullptr);
    ~UserSettingsStore() override;   // grava opções do balde ainda pendentes

    // Le `settings.bin`; ausente/corrompido mantem os padroes de fabrica. Na primeira execucao
    // migra apelido/ultimo endereco do Coop que ainda estavam no QSettings. Devolve true se leu
    // um arquivo valido do disco.
    bool Initialize(const QString& data_dir = {});

    [[nodiscard]] const UserSettings& Settings() const noexcept { return settings_; }
    // Sanitiza, guarda em memoria e grava. Emite settingsChanged() mesmo se o disco falhar:
    // o valor vale para a sessao atual (o arquivo e a persistencia, nao a verdade).
    void SetSettings(const UserSettings& settings);
    // F9a: atualiza a identidade do Coop, mesclando com o que ja esta em disco. `last_address`
    // ausente = nao mexer (criar sala nao tem endereco de destino e nao pode apagar o do convite).
    void UpdateCoopIdentity(const std::string& nick, const std::optional<std::string>& last_address);
    // F66: servidor das salas online ("" = o padrão). Também mescla com o disco.
    void UpdateCoopRoomServer(const std::string& server);
    // F23b: opcoes do balde. Valem na hora em memoria; o disco e gravado kBucketSaveDelayMs depois da
    // ultima mudanca (arrastar o slider nao vira uma gravacao por passo). Nao emite settingsChanged.
    void UpdateBucketOptions(const BucketSettings& options);
    void UpdateLineworkEraser(const LineworkEraserSettings& eraser);
    void UpdateSheetGuides(const SheetGuideSettings& guides);   // F41h/F41i. Mesma regra.
    void UpdateWandOptions(const BucketSettings& options);   // F23f, mesma regra
    // F30: cores recentes e paleta extraida de imagem. Mesma regra de debounce das opcoes de ferramenta.
    void AddRecentColor(Draw::Color32 color);
    // Troca `old_color` por `color` no mesmo lugar da lista (RecentColorTracker: quem ainda está
    // acertando a cor). Se `old_color` não está lá, `color` entra na frente.
    void ReplaceRecentColor(Draw::Color32 old_color, Draw::Color32 color);
    void RemoveRecentColor(Draw::Color32 color);
    void SetImagePalette(const std::vector<Draw::Color32>& palette);
    // F40d: paletas nomeadas da biblioteca. Arquivo proprio (palettes.bin), avisa paletteChanged.
    [[nodiscard]] const PaletteLibrary& Palettes() const noexcept { return palette_library_; }
    void UpdatePaletteLibrary(const Draw::PaletteLibrary& library);
    // F43: formato do seletor de cor. Mesma regra: vale na hora, grava depois, sem settingsChanged.
    void UpdateColorWheelShape(ColorWheelShape shape);
    void UpdateColorLoupe(bool enabled);   // F43e
    // F50: arquivos abertos por último ("Abrir recente"). Valem na hora e gravam depois, como as
    // cores recentes. Avisam por recentFilesChanged, não por settingsChanged.
    void AddRecentFile(const QString& path);
    void RemoveRecentFile(const QString& path);
    void ClearRecentFiles();
    // F42: última escolha do diálogo de exportação. Vale na hora, grava depois, sem settingsChanged.
    void UpdateExportOptions(const ExportSettings& options);
    void UpdateGradients(const GradientLibrary& gradients);   // F55. Mesma regra.
    // F25: vermelho da máscara no canvas, à mostra ou oculto. Mesma regra.
    void UpdateMaskTint(bool shown);
    void AddRecentBrush(const QString& preset_id);   // F40b. Mesma regra.
    void UpdateBrushPreview(bool shown);   // F40c: prévia embaixo da paleta. Mesma regra.
    // F34c: atalhos de pincel da barra da esquerda. Mesma regra de debounce.
    void SetFavoritePresets(const FavoritePresetsData& favorites);
    // F34e: ordem única da barra (fixas e atalhos). Mesma regra de debounce.
    void SetStripOrder(const ToolStripOrderData& order);
    // Volta aos padroes de fabrica (o dialogo "Restaurar padrões").
    void ResetToDefaults();

    void SaveNow();

signals:
    void settingsChanged();
    // F30: o widget de amostras se atualiza sem disparar ApplyUserSettings (evita loop).
    void paletteChanged();
    void recentFilesChanged();   // F50

private:
    template <typename Option>
    void UpdateToolOption(Option& current, Option changed, void (*sanitize)(Option&) noexcept);

    // Muda só o que `change` toca, sobre o que está em disco, e grava já.
    void ChangeOnDisk(const std::function<void(UserSettings&)>& change);
    void MigrateLegacySettings();
    // Os campos que mudam no uso e são gravados com atraso (bucket_save_timer_).
    static void CopyDelayedFields(const UserSettings& from, UserSettings& to);
    void SaveDelayedFields();

    QString path_;
    QString palettes_path_;
    UserSettings settings_;
    PaletteLibrary palette_library_;   // F40d
    QTimer bucket_save_timer_;
};

} // namespace Draw
