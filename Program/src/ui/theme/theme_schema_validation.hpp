#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <initializer_list>
#include <span>
#include <string_view>

namespace Draw::ThemeSchema {

struct LineColumn {
    int line = 0;
    int column = 0;
};

/// Converte um deslocamento de bytes UTF-8 em linha e coluna (base 1).
[[nodiscard]] LineColumn ComputeLineColumn(const QByteArray& bytes, int offset);

/// Verifica se uma cor está em formato seguro (#RGB/#RRGGBB/#AARRGGBB/#RRRRGGGGBBBB ou rgb/rgba).
[[nodiscard]] bool IsValidThemeColor(const QString& value);

/// Verifica se uma string textual (ex.: família tipográfica) é segura para QSS.
[[nodiscard]] bool IsValidSafeString(const QString& value);

/// Garante que o objeto JSON não possui nenhuma chave fora da lista permitida.
[[nodiscard]] bool RejectUnknownKeys(
    const QJsonObject& obj,
    std::initializer_list<const char*> allowed_keys,
    std::string_view context_path,
    QString& out_error);

[[nodiscard]] bool RejectUnknownKeyList(
    const QJsonObject& obj,
    std::span<const QString> allowed_keys,
    std::string_view context_path,
    QString& out_error);

[[nodiscard]] bool ReadSectionObject(
    const QJsonObject& parent,
    const char* key,
    std::string_view context_path,
    QJsonObject& out_obj,
    bool& out_present,
    QString& out_error);

[[nodiscard]] bool ReadColorField(
    const QJsonObject& obj,
    const char* key,
    std::string_view context_path,
    QString& target,
    QString& out_error);

[[nodiscard]] bool ReadStringField(
    const QJsonObject& obj,
    const char* key,
    std::string_view context_path,
    QString& target,
    QString& out_error);

[[nodiscard]] bool ReadIntField(
    const QJsonObject& obj,
    const char* key,
    int min_val,
    int max_val,
    std::string_view context_path,
    int& target,
    QString& out_error);

[[nodiscard]] bool ReadDoubleField(
    const QJsonObject& obj,
    const char* key,
    double min_val,
    double max_val,
    std::string_view context_path,
    double& target,
    QString& out_error);

} // namespace Draw::ThemeSchema
