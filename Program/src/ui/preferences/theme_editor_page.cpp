#include "theme_editor_page.hpp"
#include "../theme/theme_storage.hpp"
#include "theme_editor_support.hpp"
#include "theme_preview_session.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kNameColumn = 0;
constexpr int kValueColumn = 1;
constexpr int kNameColumnWidth = 260;
constexpr int kSwatchSizePx = 20;
constexpr int kDecimalPlaces = 2;
constexpr double kDecimalStep = 0.1;
constexpr char kColorsSection[] = "colors";
constexpr char kMetricsSection[] = "metrics";
constexpr char kThemeFileFilter[] = DRAW_UI_TEXT("Draw::UiText", "Tema DRAW (*.theme);;Todos os arquivos (*)");

using namespace ThemeEditorSupport;

} // namespace

ThemeEditorPage::ThemeEditorPage(const ThemeSpec& initial, QWidget* parent)
    : QWidget(parent), current_(initial) {
    auto* layout = new QVBoxLayout(this);

    auto* note = new QLabel(
        UiText::tr("As mudanças aparecem na hora. OK guarda; Cancelar volta ao tema anterior. "
        "Alguns tamanhos e espaços só mudam por inteiro ao reabrir o DRAW."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);

    layout->addLayout(MakePresetRow());

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(UiText::tr("Buscar campo (ex.: button, radius, text)..."));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    tree_ = new QTreeWidget(this);
    tree_->setColumnCount(2);
    tree_->setHeaderLabels({UiText::tr("Campo"), UiText::tr("Valor")});
    tree_->setColumnWidth(kNameColumn, kNameColumnWidth);
    tree_->setSelectionMode(QAbstractItemView::NoSelection);
    layout->addWidget(tree_, 1);
    BuildTree();

    error_label_ = new QLabel(this);
    error_label_->setWordWrap(true);
    error_label_->setStyleSheet(
        QStringLiteral("color: %1;").arg(current_.colors.semantic.danger));
    error_label_->hide();
    layout->addWidget(error_label_);

    auto* buttons = new QHBoxLayout();
    auto* btn_default = new QPushButton(UiText::tr("Restaurar Soft Graphite"), this);
    auto* btn_import = new QPushButton(UiText::tr("Importar..."), this);
    auto* btn_export = new QPushButton(UiText::tr("Exportar..."), this);
    buttons->addWidget(btn_default);
    buttons->addStretch(1);
    buttons->addWidget(btn_import);
    buttons->addWidget(btn_export);
    layout->addLayout(buttons);

    connect(search_, &QLineEdit::textChanged, this, &ThemeEditorPage::ApplyFilter);
    connect(btn_default, &QPushButton::clicked, this,
            [this]() { SetSpec(ThemePresets::SoftGraphite()); });
    connect(btn_import, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, UiText::tr("Importar tema"), QString(),
                                                          UiText::tr(kThemeFileFilter));
        if (!path.isEmpty()) {
            ImportFrom(path);
        }
    });
    connect(btn_export, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(this, UiText::tr("Exportar tema"), "meu.theme",
                                                          UiText::tr(kThemeFileFilter));
        if (!path.isEmpty()) {
            ExportTo(path);
        }
    });
}

QLayout* ThemeEditorPage::MakePresetRow() {
    auto* row = new QHBoxLayout();
    row->addWidget(new QLabel(UiText::tr("Tema:"), this));
    presets_ = new QComboBox(this);
    presets_->setObjectName(QStringLiteral("themePresets"));
    for (const ThemePresets::Entry& preset : ThemePresets::All()) {
        presets_->addItem(UiText::tr(preset.name));
    }
    presets_->setPlaceholderText(UiText::tr("Personalizado"));
    row->addWidget(presets_, 1);
    ShowPreset();
    connect(presets_, &QComboBox::activated, this, [this](int index) {
        SetSpec(ThemePresets::All()[static_cast<size_t>(index)].build());
    });
    return row;
}

// Mexeu num campo, deixa de ser um dos prontos.
void ThemeEditorPage::ShowPreset() {
    const auto& all = ThemePresets::All();
    const auto found = std::find_if(all.begin(), all.end(), [this](const ThemePresets::Entry& preset) {
        return SameTheme(preset.build(), current_);
    });
    presets_->setCurrentIndex(found == all.end() ? -1 : static_cast<int>(found - all.begin()));
}

void ThemeEditorPage::BuildTree() {
    const QJsonObject root = SpecToJson(current_);
    for (const char* section : {kColorsSection, kMetricsSection}) {
        auto* item = new QTreeWidgetItem(tree_);
        item->setText(kNameColumn, GroupLabel(QString::fromLatin1(section)));
        item->setFirstColumnSpanned(true);
        item->setExpanded(true);
        AddGroup(item, QString::fromLatin1(section), root.value(QLatin1String(section)).toObject());
    }
    LoadValues(current_);
}

void ThemeEditorPage::AddGroup(QTreeWidgetItem* parent, const QString& path,
                               const QJsonObject& object) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QString child_path = path + QLatin1Char('.') + it.key();
        if (it.value().isObject()) {
            auto* group = new QTreeWidgetItem(parent);
            group->setText(kNameColumn, GroupLabel(it.key()));
            group->setToolTip(kNameColumn, child_path);
            group->setFirstColumnSpanned(true);
            AddGroup(group, child_path, it.value().toObject());
            continue;
        }
        AddField(parent, child_path, it.key(), it.value());
    }
}

void ThemeEditorPage::AddField(QTreeWidgetItem* parent, const QString& path, const QString& key,
                               const QJsonValue& value) {
    Field field;
    field.path = path;
    field.item = new QTreeWidgetItem(parent);
    field.item->setText(kNameColumn, key);
    field.item->setToolTip(kNameColumn, path);

    if (value.isString()) {
        field.kind = path.startsWith(QLatin1String(kColorsSection)) ? FieldKind::Color
                                                                    : FieldKind::Text;
        auto* container = new QWidget(tree_);
        auto* row = new QHBoxLayout(container);
        row->setContentsMargins(0, 0, 0, 0);
        field.line = new QLineEdit(container);
        if (field.kind == FieldKind::Color) {
            auto* swatch = new QToolButton(container);
            swatch->setFixedSize(kSwatchSizePx, kSwatchSizePx);
            swatch->setToolTip(UiText::tr("Escolher cor..."));
            row->addWidget(swatch);
            QLineEdit* line = field.line;
            connect(line, &QLineEdit::textChanged, swatch,
                    [swatch](const QString& text) { UpdateSwatch(swatch, text); });
            connect(swatch, &QToolButton::clicked, this, [this, line]() {
                const QColor picked = QColorDialog::getColor(
                    ParseThemeColor(line->text()), this, UiText::tr("Escolher cor"),
                    QColorDialog::ShowAlphaChannel);
                if (picked.isValid()) {
                    const bool keep_rgba = line->text().trimmed().startsWith(QLatin1String("rgba"));
                    line->setText(FormatThemeColor(picked, keep_rgba));
                    CommitEdits();
                }
            });
        }
        row->addWidget(field.line, 1);
        connect(field.line, &QLineEdit::editingFinished, this, &ThemeEditorPage::CommitEdits);
        field.editor = container;
    } else if (IsDecimalPath(path)) {
        field.kind = FieldKind::Decimal;
        field.decimal = new QDoubleSpinBox(tree_);
        field.decimal->setDecimals(kDecimalPlaces);
        field.decimal->setSingleStep(kDecimalStep);
        field.decimal->setRange(kMinThemeBorderPx, kMaxThemePresetFontPt);
        field.decimal->setKeyboardTracking(false);
        connect(field.decimal, &QDoubleSpinBox::valueChanged, this, &ThemeEditorPage::CommitEdits);
        field.editor = field.decimal;
    } else {
        field.kind = FieldKind::Integer;
        field.integer = new QSpinBox(tree_);
        field.integer->setRange(kMinThemeSignedMarginPx, kMaxThemeDimensionPx);
        field.integer->setSuffix(" px");
        field.integer->setKeyboardTracking(false);
        connect(field.integer, &QSpinBox::valueChanged, this, &ThemeEditorPage::CommitEdits);
        field.editor = field.integer;
    }
    field.editor->setObjectName(path);
    tree_->setItemWidget(field.item, kValueColumn, field.editor);
    fields_.push_back(field);
}

void ThemeEditorPage::LoadValues(const ThemeSpec& spec) {
    loading_ = true;
    const QJsonObject root = SpecToJson(spec);
    for (const Field& field : fields_) {
        const QJsonValue value = ValueAt(root, field.path.split(QLatin1Char('.')));
        if (field.line) {
            field.line->setText(value.toString());
        } else if (field.integer) {
            const QSignalBlocker blocker(field.integer);
            field.integer->setValue(value.toInt());
        } else if (field.decimal) {
            const QSignalBlocker blocker(field.decimal);
            field.decimal->setValue(value.toDouble());
        }
    }
    loading_ = false;
}

QJsonObject ThemeEditorPage::CollectJson() const {
    QJsonObject root = SpecToJson(current_);
    for (const Field& field : fields_) {
        QJsonValue value;
        if (field.line) {
            value = field.line->text();
        } else if (field.integer) {
            value = field.integer->value();
        } else if (field.decimal) {
            value = field.decimal->value();
        }
        SetValueAt(root, field.path.split(QLatin1Char('.')), 0, value);
    }
    return root;
}

void ThemeEditorPage::CommitEdits() {
    if (loading_) {
        return;
    }
    ThemeSpec candidate;
    const QByteArray bytes = QJsonDocument(CollectJson()).toJson();
    const ThemeLoadResult result = ThemeStorage::Parse(bytes, candidate, current_);
    if (!result.ok) {
        // Recusado: os campos voltam ao ultimo tema valido (senao o valor invalido ficaria no
        // widget e reprovaria toda edicao seguinte). A mensagem diz o que foi recusado.
        LoadValues(current_);
        ShowError(result.error_message);
        return;
    }
    ShowError(QString());
    if (SameTheme(candidate, current_)) {
        return;
    }
    current_ = candidate;
    ShowPreset();
    emit specChanged(current_);
}

void ThemeEditorPage::ShowError(const QString& message) {
    last_error_ = message;
    error_label_->setText(message);
    error_label_->setVisible(!message.isEmpty());
}

void ThemeEditorPage::SetSpec(const ThemeSpec& spec) {
    current_ = spec;
    ShowPreset();
    LoadValues(current_);
    ShowError(QString());
    emit specChanged(current_);
}

bool ThemeEditorPage::ImportFrom(const QString& path) {
    ThemeSpec loaded;
    const ThemeLoadResult result = ThemeStorage::LoadFromFile(path, loaded);
    if (!result.ok) {
        ShowError(result.FormattedSummary());
        return false;
    }
    SetSpec(loaded);
    return true;
}

bool ThemeEditorPage::ExportTo(const QString& path) {
    QString error;
    if (!ThemeStorage::SaveToFile(path, current_, &error)) {
        ShowError(error);
        return false;
    }
    ShowError(QString());
    return true;
}

void ThemeEditorPage::ApplyFilter(const QString& text) {
    const QString query = text.trimmed();
    for (const Field& field : fields_) {
        bool match = query.isEmpty() || field.path.contains(query, Qt::CaseInsensitive);
        for (QTreeWidgetItem* up = field.item->parent(); !match && up; up = up->parent()) {
            match = up->text(kNameColumn).contains(query, Qt::CaseInsensitive);
        }
        field.item->setHidden(!match);
    }
    // Grupo sem nenhum campo visivel some (de baixo para cima: subgrupos antes das secoes).
    for (int s = 0; s < tree_->topLevelItemCount(); ++s) {
        QTreeWidgetItem* section = tree_->topLevelItem(s);
        int visible_in_section = 0;
        for (int g = 0; g < section->childCount(); ++g) {
            QTreeWidgetItem* group = section->child(g);
            int visible = 0;
            for (int f = 0; f < group->childCount(); ++f) {
                visible += group->child(f)->isHidden() ? 0 : 1;
            }
            group->setHidden(visible == 0);
            group->setExpanded(!query.isEmpty() && visible > 0);
            visible_in_section += visible;
        }
        section->setHidden(visible_in_section == 0);
    }
}

const ThemeEditorPage::Field* ThemeEditorPage::FindField(const QString& path) const {
    for (const Field& field : fields_) {
        if (field.path == path) {
            return &field;
        }
    }
    return nullptr;
}

QWidget* ThemeEditorPage::EditorFor(const QString& path) const {
    const Field* field = FindField(path);
    return field ? field->editor : nullptr;
}

bool ThemeEditorPage::IsFieldVisible(const QString& path) const {
    const Field* field = FindField(path);
    if (!field) {
        return false;
    }
    for (const QTreeWidgetItem* item = field->item; item; item = item->parent()) {
        if (item->isHidden()) {
            return false;
        }
    }
    return true;
}

bool ThemeEditorPage::SetFieldText(const QString& path, const QString& text) {
    const Field* field = FindField(path);
    if (!field) {
        return false;
    }
    if (field->line) {
        field->line->setText(text);
        CommitEdits();
    } else if (field->integer) {
        field->integer->setValue(text.toInt());
    } else if (field->decimal) {
        field->decimal->setValue(text.toDouble());
    }
    return last_error_.isEmpty();
}

} // namespace Draw
