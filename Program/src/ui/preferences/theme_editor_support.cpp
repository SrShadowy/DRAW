#include "theme_editor_support.hpp"
#include "../theme/theme_metrics_codec.hpp"
#include "../theme/theme_storage.hpp"
#include "../common/ui_text.hpp"
#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QToolButton>
#include <algorithm>
#include <vector>

namespace Draw::ThemeEditorSupport {

namespace {

constexpr int kOpaqueAlpha = 255;

} // namespace

QString GroupLabel(const QString& key) {
    const QHash<QString, QString> kLabels = {
        {"colors", UiText::tr("Cores")},
        {"metrics", UiText::tr("Métricas")},
        {"surface", UiText::tr("Superfícies")},
        {"border", UiText::tr("Bordas")},
        {"text", UiText::tr("Texto")},
        {"brand", UiText::tr("Marca")},
        {"semantic", UiText::tr("Semântico")},
        {"button", UiText::tr("Botões")},
        {"dock", UiText::tr("Painéis encaixados")},
        {"input", UiText::tr("Campos de entrada")},
        {"list", UiText::tr("Listas")},
        {"menu", UiText::tr("Menus")},
        {"modal", UiText::tr("Diálogos")},
        {"panel", UiText::tr("Painéis")},
        {"scrollbar", UiText::tr("Barras de rolagem")},
        {"shape", UiText::tr("Formas")},
        {"slider", UiText::tr("Sliders")},
        {"statusbar", UiText::tr("Barra de status")},
        {"tab", UiText::tr("Abas")},
        {"tooltip", UiText::tr("Dicas")},
        {"typography", UiText::tr("Tipografia")},
    };
    return kLabels.value(key, key);
}

// O .theme aceita #RGB/#RRGGBB/#AARRGGBB, rgb(), rgba() com alfa 0..255 e "transparent".
QColor ParseThemeColor(const QString& text) {
    static const QRegularExpression kRgba(
        QStringLiteral("^rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*(?:,\\s*(\\d+)\\s*)?\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kRgba.match(text.trimmed()); m.hasMatch()) {
        const int alpha = m.captured(4).isEmpty() ? kOpaqueAlpha : m.captured(4).toInt();
        return QColor(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt(), alpha);
    }
    if (text.trimmed() == QStringLiteral("transparent")) {
        return QColor(Qt::transparent);
    }
    return QColor::fromString(text.trimmed());
}

QString FormatThemeColor(const QColor& color, bool keep_rgba) {
    if (keep_rgba || color.alpha() != kOpaqueAlpha) {
        return QStringLiteral("rgba(%1, %2, %3, %4)")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue())
            .arg(color.alpha());
    }
    return color.name(QColor::HexRgb);
}

void UpdateSwatch(QToolButton* swatch, const QString& text) {
    const QColor color = ParseThemeColor(text);
    // So entra no QSS o que o proprio texto validado produz (nunca o texto cru do usuario).
    const QString css =
        color.isValid() ? FormatThemeColor(color, true) : QStringLiteral("transparent");
    swatch->setStyleSheet(
        QStringLiteral("QToolButton { background: %1; border: 1px solid gray; }").arg(css));
}

QJsonValue ValueAt(const QJsonObject& root, const QStringList& keys) {
    QJsonValue node = root;
    for (const QString& key : keys) {
        node = node.toObject().value(key);
    }
    return node;
}

void SetValueAt(QJsonObject& object, const QStringList& keys, int depth, const QJsonValue& value) {
    const QString& key = keys[depth];
    if (depth == keys.size() - 1) {
        object.insert(key, value);
        return;
    }
    QJsonObject child = object.value(key).toObject();
    SetValueAt(child, keys, depth + 1, value);
    object.insert(key, child);
}

bool IsDecimalPath(const QString& path) {
    static const std::vector<QString> kDecimalPaths = ThemeSchema::DecimalMetricPaths();
    return std::find(kDecimalPaths.begin(), kDecimalPaths.end(), path) != kDecimalPaths.end();
}

QJsonObject SpecToJson(const ThemeSpec& spec) {
    return QJsonDocument::fromJson(ThemeStorage::Serialize(spec)).object();
}

} // namespace Draw::ThemeEditorSupport
