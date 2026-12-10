#include "theme_schema_validation.hpp"
#include "theme_storage.hpp"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace Draw::ThemeSchema {

namespace {

[[nodiscard]] bool HasDisallowedQssChars(const QString& value) {
    for (QChar ch : value) {
        if (ch == u';' || ch == u'{' || ch == u'}' ||
            ch == u'\r' || ch == u'\n' || ch == u'\0') {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool ParseRgbChannel(const QString& text) {
    bool ok = false;
    const int val = text.trimmed().toInt(&ok, 10);
    return ok && val >= 0 && val <= 255;
}

[[nodiscard]] bool ParseAlphaChannel(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.contains(u'.')) {
        bool ok = false;
        const double val = trimmed.toDouble(&ok);
        return ok && std::isfinite(val) && val >= 0 && val <= 1;
    }

    bool ok = false;
    const int val = trimmed.toInt(&ok, 10);
    return ok && val >= 0 && val <= 255;
}

[[nodiscard]] QString JoinFieldPath(std::string_view context_path, const char* key) {
    return QStringLiteral("%1.%2").arg(
        QString::fromUtf8(context_path.data(), static_cast<int>(context_path.size())),
        QString::fromUtf8(key));
}

} // namespace

LineColumn ComputeLineColumn(const QByteArray& bytes, int offset) {
    const int clamped = std::clamp(offset, 0, static_cast<int>(bytes.size()));
    LineColumn pos{1, 1};

    for (int i = 0; i < clamped; ++i) {
        const unsigned char ch = static_cast<unsigned char>(bytes.at(i));
        if (ch == '\n') {
            ++pos.line;
            pos.column = 1;
            continue;
        }
        if (ch != '\r' && (ch & 0xC0u) != 0x80u) {
            ++pos.column;
        }
    }
    return pos;
}

bool IsValidThemeColor(const QString& value) {
    if (value.isEmpty() || HasDisallowedQssChars(value)) {
        return false;
    }

    const QString trimmed = value.trimmed();
    if (trimmed != value || trimmed.size() > kMaxThemeStringLength) {
        return false;
    }

    if (trimmed == QStringLiteral("transparent")) {
        return true;
    }

    static const QRegularExpression kHexRegex(
        QStringLiteral("^#([0-9A-Fa-f]{3}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{8}|[0-9A-Fa-f]{12})$"));
    if (kHexRegex.match(trimmed).hasMatch()) {
        return true;
    }

    static const QRegularExpression kRgbRegex(
        QStringLiteral("^rgb\\(\\s*([^,]+)\\s*,\\s*([^,]+)\\s*,\\s*([^)]+)\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kRgbRegex.match(trimmed); m.hasMatch()) {
        return ParseRgbChannel(m.captured(1)) &&
               ParseRgbChannel(m.captured(2)) &&
               ParseRgbChannel(m.captured(3));
    }

    static const QRegularExpression kRgbaRegex(
        QStringLiteral("^rgba\\(\\s*([^,]+)\\s*,\\s*([^,]+)\\s*,\\s*([^,]+)\\s*,\\s*([^)]+)\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kRgbaRegex.match(trimmed); m.hasMatch()) {
        return ParseRgbChannel(m.captured(1)) &&
               ParseRgbChannel(m.captured(2)) &&
               ParseRgbChannel(m.captured(3)) &&
               ParseAlphaChannel(m.captured(4));
    }

    return false;
}

bool IsValidSafeString(const QString& value) {
    if (value.trimmed().isEmpty() || value.size() > kMaxThemeStringLength) {
        return false;
    }
    return !HasDisallowedQssChars(value);
}

[[nodiscard]] QString FormatUnknownKeyError(std::string_view context_path, const QString& key) {
    return QStringLiteral("Chave desconhecida '%1.%2'. Verifique a grafia no arquivo .theme.")
        .arg(QString::fromUtf8(context_path.data(), static_cast<int>(context_path.size())), key);
}

bool RejectUnknownKeys(
    const QJsonObject& obj,
    std::initializer_list<const char*> allowed_keys,
    std::string_view context_path,
    QString& out_error) {
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const QString& key = it.key();
        bool found = false;
        for (const char* allowed : allowed_keys) {
            if (key == QLatin1String(allowed)) {
                found = true;
                break;
            }
        }
        if (!found) {
            out_error = FormatUnknownKeyError(context_path, key);
            return false;
        }
    }
    return true;
}

bool RejectUnknownKeyList(
    const QJsonObject& obj,
    std::span<const QString> allowed_keys,
    std::string_view context_path,
    QString& out_error) {
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const QString& key = it.key();
        if (std::find(allowed_keys.begin(), allowed_keys.end(), key) == allowed_keys.end()) {
            out_error = FormatUnknownKeyError(context_path, key);
            return false;
        }
    }
    return true;
}

bool ReadSectionObject(
    const QJsonObject& parent,
    const char* key,
    std::string_view context_path,
    QJsonObject& out_obj,
    bool& out_present,
    QString& out_error) {
    const QLatin1String key_str(key);
    if (!parent.contains(key_str)) {
        out_present = false;
        return true;
    }

    const QJsonValue val = parent.value(key_str);
    if (!val.isObject()) {
        out_error = QStringLiteral("Seção '%1' inválida: esperado um objeto JSON.")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    out_obj = val.toObject();
    out_present = true;
    return true;
}

bool ReadColorField(
    const QJsonObject& obj,
    const char* key,
    std::string_view context_path,
    QString& target,
    QString& out_error) {
    const QLatin1String key_str(key);
    if (!obj.contains(key_str)) {
        return true;
    }

    const QJsonValue val = obj.value(key_str);
    if (!val.isString()) {
        out_error = QStringLiteral("Cor '%1' deve ser texto hexadecimal ou rgba(...).")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    const QString color = val.toString();
    if (!IsValidThemeColor(color)) {
        out_error = QStringLiteral("Cor inválida em '%1': '%2' (use #RGB, #RRGGBB, #AARRGGBB ou rgba(r,g,b,a)).")
                        .arg(JoinFieldPath(context_path, key), color);
        return false;
    }

    target = color;
    return true;
}

bool ReadStringField(
    const QJsonObject& obj,
    const char* key,
    std::string_view context_path,
    QString& target,
    QString& out_error) {
    const QLatin1String key_str(key);
    if (!obj.contains(key_str)) {
        return true;
    }

    const QJsonValue val = obj.value(key_str);
    if (!val.isString()) {
        out_error = QStringLiteral("Campo '%1' deve ser uma string de texto válida.")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    const QString text = val.toString();
    if (!IsValidSafeString(text)) {
        out_error = QStringLiteral("Texto inválido ou com caracteres proibidos ({ } ;) em '%1'.")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    target = text;
    return true;
}

bool ReadIntField(
    const QJsonObject& obj,
    const char* key,
    int min_val,
    int max_val,
    std::string_view context_path,
    int& target,
    QString& out_error) {
    const QLatin1String key_str(key);
    if (!obj.contains(key_str)) {
        return true;
    }

    const QJsonValue val = obj.value(key_str);
    if (!val.isDouble()) {
        out_error = QStringLiteral("Métrica inteira '%1' deve ser um número.")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    const double num = val.toDouble();
    if (!std::isfinite(num) || std::trunc(num) != num ||
        num < static_cast<double>(min_val) || num > static_cast<double>(max_val)) {
        out_error = QStringLiteral("Valor inválido em '%1': esperado número inteiro entre %2 e %3.")
                        .arg(JoinFieldPath(context_path, key))
                        .arg(min_val)
                        .arg(max_val);
        return false;
    }

    target = static_cast<int>(num);
    return true;
}

bool ReadDoubleField(
    const QJsonObject& obj,
    const char* key,
    double min_val,
    double max_val,
    std::string_view context_path,
    double& target,
    QString& out_error) {
    const QLatin1String key_str(key);
    if (!obj.contains(key_str)) {
        return true;
    }

    const QJsonValue val = obj.value(key_str);
    if (!val.isDouble()) {
        out_error = QStringLiteral("Métrica '%1' deve ser numérica.")
                        .arg(JoinFieldPath(context_path, key));
        return false;
    }

    const double num = val.toDouble();
    if (!std::isfinite(num) || num < min_val || num > max_val) {
        out_error = QStringLiteral("Valor fora dos limites em '%1': esperado entre %2 e %3.")
                        .arg(JoinFieldPath(context_path, key))
                        .arg(min_val)
                        .arg(max_val);
        return false;
    }

    target = num;
    return true;
}

} // namespace Draw::ThemeSchema
