#pragma once

#include "../theme/theme_spec.hpp"
#include <QJsonObject>
#include <QString>
#include <QWidget>
#include <vector>

class QComboBox;
class QLayout;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

namespace Draw {

// F16 — Preferencias -> Tema: editor do tema (cores + metricas).
//
// Gerado a partir do proprio JSON do .theme (ThemeStorage::Serialize), entao todo campo do esquema
// aparece sem lista paralela para manter. Cada edicao remonta o JSON e passa pelo ThemeStorage::Parse
// (a mesma validacao estrita do arquivo): valido -> `specChanged` (o dialogo pre-visualiza ao vivo);
// invalido -> mensagem na pagina e o tema atual fica como estava.
class ThemeEditorPage : public QWidget {
    Q_OBJECT

public:
    explicit ThemeEditorPage(const ThemeSpec& initial, QWidget* parent = nullptr);

    [[nodiscard]] const ThemeSpec& Current() const noexcept { return current_; }
    [[nodiscard]] const QString& LastError() const noexcept { return last_error_; }

    // Recarrega todos os campos e emite specChanged (Restaurar padrao, Importar).
    void SetSpec(const ThemeSpec& spec);
    // Le e valida um .theme; falha mostra o erro e nao muda nada.
    bool ImportFrom(const QString& path);
    bool ExportTo(const QString& path);
    void ApplyFilter(const QString& text);

    // Editor de um campo pelo caminho JSON ("colors.surface.window", "metrics.button.radius_px").
    [[nodiscard]] QWidget* EditorFor(const QString& path) const;
    [[nodiscard]] bool IsFieldVisible(const QString& path) const;
    // Mesmo caminho de uma edicao do usuario (usado pelos editores e pelos testes).
    bool SetFieldText(const QString& path, const QString& text);

signals:
    void specChanged(const Draw::ThemeSpec& spec);

private:
    enum class FieldKind { Color, Text, Integer, Decimal };
    struct Field {
        QString path;
        FieldKind kind = FieldKind::Text;
        QTreeWidgetItem* item = nullptr;
        QLineEdit* line = nullptr;
        QSpinBox* integer = nullptr;
        QDoubleSpinBox* decimal = nullptr;
        QWidget* editor = nullptr;   // o que vai na celula (linha + amostra de cor, ou o spin)
    };

    [[nodiscard]] QLayout* MakePresetRow();
    void ShowPreset();
    void BuildTree();
    void AddGroup(QTreeWidgetItem* parent, const QString& path, const QJsonObject& object);
    void AddField(QTreeWidgetItem* parent, const QString& path, const QString& key,
                  const QJsonValue& value);
    void LoadValues(const ThemeSpec& spec);
    void CommitEdits();
    void ShowError(const QString& message);
    [[nodiscard]] QJsonObject CollectJson() const;
    [[nodiscard]] const Field* FindField(const QString& path) const;

    ThemeSpec current_;
    QString last_error_;
    bool loading_ = false;
    QComboBox* presets_ = nullptr;
    QLineEdit* search_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QLabel* error_label_ = nullptr;
    std::vector<Field> fields_;
};

} // namespace Draw
