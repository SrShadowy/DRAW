#pragma once

#include "theme_metrics.hpp"
#include "theme_schema_validation.hpp"

#include <QJsonObject>
#include <QString>
#include <array>
#include <string_view>
#include <vector>

namespace Draw::ThemeSchema {

template <typename Group>
struct IntMetricEntry {
    const char* key;
    int Group::* member;
    int min_val;
    int max_val;
};

template <typename Group, std::size_t N>
[[nodiscard]] QJsonObject EncodeIntGroup(
    const Group& group,
    const std::array<IntMetricEntry<Group>, N>& fields) {
    QJsonObject obj;
    for (const auto& entry : fields) {
        obj.insert(QLatin1String(entry.key), group.*(entry.member));
    }
    return obj;
}

template <typename Group, std::size_t N>
[[nodiscard]] bool DecodeIntGroup(
    const QJsonObject& parent,
    const char* section_key,
    std::string_view context_path,
    const std::array<IntMetricEntry<Group>, N>& fields,
    Group& target,
    QString& out_error) {
    QJsonObject group_obj;
    bool present = false;
    if (!ReadSectionObject(parent, section_key, "metrics", group_obj, present, out_error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    std::vector<QString> allowed;
    allowed.reserve(N);
    for (const auto& entry : fields) {
        allowed.push_back(QLatin1String(entry.key));
    }
    if (!RejectUnknownKeyList(group_obj, allowed, context_path, out_error)) {
        return false;
    }

    for (const auto& entry : fields) {
        if (!ReadIntField(
                group_obj, entry.key, entry.min_val, entry.max_val,
                context_path, target.*(entry.member), out_error)) {
            return false;
        }
    }
    return true;
}

/// Serializa os 14 grupos de dimensões, tipografia e espaçamentos de ThemeMetrics para JSON.
[[nodiscard]] QJsonObject SerializeMetrics(const ThemeMetrics& metrics);

/// Valida e aplica sobre out_metrics os grupos presentes em obj (rejeita chaves ou faixas inválidas).
[[nodiscard]] bool DeserializeMetrics(
    const QJsonObject& obj,
    ThemeMetrics& out_metrics,
    QString& out_error);

/// Caminhos JSON ("metrics.typography.preset_font_pt") dos campos double. O JSON grava um double
/// inteiro sem casa decimal, entao o tipo vem destas tabelas, nao do valor (editor de tema, F16).
[[nodiscard]] std::vector<QString> DecimalMetricPaths();

} // namespace Draw::ThemeSchema
