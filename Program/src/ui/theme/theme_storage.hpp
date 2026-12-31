#pragma once

#include "theme_spec.hpp"
#include <QByteArray>
#include <QString>

namespace Draw {

/// Nome padrão do arquivo .theme criado e carregado na inicialização.
inline constexpr char kDefaultThemeFileName[] = "draw.theme";

/// Pasta do tema no lugar da do executável. Os testes a usam: o executável deles mora ao lado do DRAW
/// de quem compila, e sem isto gravariam por cima do tema da pessoa.
inline constexpr char kThemeFolderEnvVar[] = "DRAW_THEME_FOLDER";

/// Metadados de formato e versão do esquema de persistência .theme.
inline constexpr char kThemeFileFormatId[] = "draw-theme";
inline constexpr int kThemeFileFormatVersion = 1;

/// Limites nomeados de validação para impedir valores inválidos ou perigosos no .theme.
inline constexpr qint64 kMaxThemeFileBytes = 256 * 1024;
inline constexpr int kMaxThemeStringLength = 256;
inline constexpr int kMinThemeFontPx = 6;
inline constexpr int kMaxThemeFontPx = 72;
inline constexpr int kMinThemeSignedMarginPx = -32;
inline constexpr int kMaxThemeSignedMarginPx = 32;
inline constexpr int kMaxThemeSpacingPx = 128;
inline constexpr int kMaxThemeDimensionPx = 512;
inline constexpr double kMinThemePresetFontPt = 4;
inline constexpr double kMaxThemePresetFontPt = 48;
inline constexpr double kMinThemeLineHeight = 0.5;
inline constexpr double kMaxThemeLineHeight = 4;
inline constexpr double kMinThemeBorderPx = 0;
inline constexpr double kMaxThemeBorderPx = 12;

/// Resultado detalhado do carregamento ou validação de um arquivo .theme.
struct ThemeLoadResult {
    bool ok = false;
    bool file_existed = false;
    QString file_path;
    QString error_message;
    int error_line = 0;
    int error_column = 0;

    [[nodiscard]] QString FormattedSummary() const;
};

/// Persistência, serialização e validação estrita de ThemeSpec em arquivo .theme.
class ThemeStorage {
public:
    /// Onde o tema do usuário é gravado neste computador (FilePathToSave com as pastas reais).
    [[nodiscard]] static QString DefaultFilePath();

    /// Ao lado do executável ou, se ali não dá para gravar (AppImage, pasta protegida do sistema),
    /// na pasta de dados do usuário.
    [[nodiscard]] static QString FilePathToSave(const QString& app_dir, const QString& data_dir);

    /// Igual a FilePathToSave, mas enquanto o usuário não gravou o dele vale o .theme que já
    /// estiver ao lado do executável, mesmo só para leitura.
    [[nodiscard]] static QString FilePathToLoad(const QString& app_dir, const QString& data_dir);

    /// Serializa o ThemeSpec completo em JSON formatado para leitura e edição.
    [[nodiscard]] static QByteArray Serialize(const ThemeSpec& spec);

    /// Parseia e valida o conteúdo em candidato isolado antes de modificar out_spec.
    [[nodiscard]] static ThemeLoadResult Parse(
        const QByteArray& bytes,
        ThemeSpec& out_spec,
        const ThemeSpec& base_spec = ThemePresets::SoftGraphite());

    /// Lê e valida um arquivo .theme sem alterar o tema global ativo.
    [[nodiscard]] static ThemeLoadResult LoadFromFile(
        const QString& path,
        ThemeSpec& out_spec,
        const ThemeSpec& base_spec = ThemePresets::SoftGraphite());

    /// Grava atomicamente um ThemeSpec em disco usando escrita segura.
    [[nodiscard]] static bool SaveToFile(
        const QString& path,
        const ThemeSpec& spec,
        QString* out_error = nullptr);

    /// Na inicialização: cria o arquivo se ausente ou aplica após validação estrita.
    /// Em falha de sintaxe ou esquema, mantém Theme::Active() intacto e detalha o erro.
    [[nodiscard]] static ThemeLoadResult LoadOrCreateActive(const QString& path = {});

    /// Persiste o tema global ativo atual para disco (caminho padrão se omitido).
    [[nodiscard]] static bool SaveActiveToFile(
        const QString& path = {},
        QString* out_error = nullptr);
};

// Igualdade de tema pelo conteúdo gravado (ThemeSpec não tem operator==).
[[nodiscard]] bool SameTheme(const ThemeSpec& a, const ThemeSpec& b);

} // namespace Draw
