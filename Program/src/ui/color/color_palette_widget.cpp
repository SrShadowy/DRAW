#include "color_palette_widget.hpp"

#include "../../brush/brush_preset.hpp"
#include "../../io/palette_library.hpp"
#include "../../io/user_settings_palette_io.hpp"
#include "../common/ui_text.hpp"
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QColor>
#include <QEvent>
#include <QGridLayout>
#include <QImage>
#include <QLabel>
#include <QLayoutItem>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kSwatchSize = 20;
constexpr int kSwatchSpacing = 2;
constexpr int kPanelMargin = 6;

QString SwatchStyle(Color32 c) {
    return QStringLiteral("QToolButton { background-color: rgb(%1,%2,%3); border: 1px solid #777; }")
        .arg(c.r).arg(c.g).arg(c.b);
}

// deleteLater: a amostra clicada é apagada durante o próprio `clicked` (clicar repõe as recentes).
void ClearGrid(QGridLayout* grid) {
    while (QLayoutItem* item = grid->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

} // namespace

ColorPaletteWidget::ColorPaletteWidget(UserSettingsStore& store, QWidget* parent)
    : QWidget(parent), store_(store) {
    BuildUi();
    connect(&store_, &UserSettingsStore::paletteChanged, this, &ColorPaletteWidget::Refresh);
    Refresh();
}

void ColorPaletteWidget::BuildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    scroll_ = new QScrollArea(this);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->viewport()->installEventFilter(this);   // largura nova = outra conta de colunas
    outer->addWidget(scroll_);
    auto* content = new QWidget(scroll_);
    scroll_->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(kPanelMargin, kPanelMargin, kPanelMargin, kPanelMargin);
    layout->setSpacing(kPanelMargin);

    auto* extract = new QPushButton(UiText::tr("Extrair paleta da imagem..."), this);
    extract->setToolTip(UiText::tr("Ler as cores dominantes de um arquivo de imagem"));
    connect(extract, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, UiText::tr("Imagem para extrair a paleta"), {},
            UiText::tr("Imagens (*.png *.jpg *.jpeg *.bmp *.ppm);;Todos os arquivos (*)"));
        if (path.isEmpty()) {
            return;
        }
        const QImage loaded(path);
        if (loaded.isNull()) {
            return;
        }
        const QImage rgba = loaded.convertToFormat(QImage::Format_RGBA8888);
        const auto palette = ExtractPalette(
            reinterpret_cast<const uint8_t*>(rgba.constBits()),
            static_cast<size_t>(rgba.sizeInBytes()) / 4u, kDefaultPaletteMaxColors);
        store_.SetImagePalette(palette);
    });

    recent_grid_ = new QGridLayout();
    recent_grid_->setSpacing(kSwatchSpacing);
    recent_grid_->setAlignment(Qt::AlignLeft);
    layout->addLayout(recent_grid_);
    layout->addWidget(new QLabel(UiText::tr("Paleta da imagem"), this));
    palette_grid_ = new QGridLayout();
    palette_grid_->setSpacing(kSwatchSpacing);
    palette_grid_->setAlignment(Qt::AlignLeft);
    layout->addLayout(palette_grid_);
    layout->addWidget(extract);

    // F40d: paletas nomeadas da biblioteca (preferencias, nunca documento).
    layout->addWidget(new QLabel(UiText::tr("Paletas"), this));
    named_combo_ = new QComboBox(this);
    named_combo_->setObjectName(QStringLiteral("namedPaletteCombo"));
    named_combo_->setToolTip(UiText::tr("Paleta nomeada da biblioteca"));
    layout->addWidget(named_combo_);
    auto* buttons = new QGridLayout();
    buttons->setSpacing(kSwatchSpacing);
    btn_new_palette_ = new QPushButton(UiText::tr("Nova"), this);
    btn_new_palette_->setObjectName(QStringLiteral("btnNewPalette"));
    btn_rename_palette_ = new QPushButton(UiText::tr("Renomear"), this);
    btn_rename_palette_->setObjectName(QStringLiteral("btnRenamePalette"));
    btn_tags_palette_ = new QPushButton(UiText::tr("Tags..."), this);
    btn_tags_palette_->setObjectName(QStringLiteral("btnTagsPalette"));
    btn_delete_palette_ = new QPushButton(UiText::tr("Excluir"), this);
    btn_delete_palette_->setObjectName(QStringLiteral("btnDeletePalette"));
    btn_import_palette_ = new QPushButton(UiText::tr("Importar..."), this);
    btn_import_palette_->setObjectName(QStringLiteral("btnImportPalette"));
    btn_export_palette_ = new QPushButton(UiText::tr("Exportar..."), this);
    btn_export_palette_->setObjectName(QStringLiteral("btnExportPalette"));
    buttons->addWidget(btn_new_palette_, 0, 0);
    buttons->addWidget(btn_rename_palette_, 0, 1);
    buttons->addWidget(btn_tags_palette_, 0, 2);
    buttons->addWidget(btn_delete_palette_, 1, 0);
    buttons->addWidget(btn_import_palette_, 1, 1);
    buttons->addWidget(btn_export_palette_, 1, 2);
    layout->addLayout(buttons);
    named_grid_ = new QGridLayout();
    named_grid_->setSpacing(kSwatchSpacing);
    named_grid_->setAlignment(Qt::AlignLeft);
    layout->addLayout(named_grid_);
    connect(named_combo_, &QComboBox::currentIndexChanged, this, [this]() { FillNamedGrid(); });
    connect(btn_new_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::NewNamedPalette);
    connect(btn_rename_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::RenameNamedPalette);
    connect(btn_tags_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::EditNamedPaletteTags);
    connect(btn_delete_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::DeleteNamedPalette);
    connect(btn_import_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::ImportNamedPalette);
    connect(btn_export_palette_, &QPushButton::clicked, this, &ColorPaletteWidget::ExportNamedPalette);
    layout->addStretch(1);
}

void ColorPaletteWidget::FillGrid(QGridLayout* grid, const std::vector<Color32>& colors) {
    ClearGrid(grid);
    for (size_t i = 0; i < colors.size(); ++i) {
        const Color32 c = colors[i];
        auto* swatch = new QToolButton(this);
        swatch->setFixedSize(kSwatchSize, kSwatchSize);
        swatch->setStyleSheet(SwatchStyle(c));
        swatch->setToolTip(QStringLiteral("R%1 G%2 B%3").arg(c.r).arg(c.g).arg(c.b));
        connect(swatch, &QToolButton::clicked, this, [this, c]() { emit colorPicked(c); });
        grid->addWidget(swatch, static_cast<int>(i) / columns_, static_cast<int>(i) % columns_);
    }
}

int ColorPaletteWidget::ColumnsThatFit() const {
    // Usar a largura do viewport fecha um loop ao encolher o painel: a barra vertical aparece,
    // o viewport estreita, cai uma coluna, o conteúdo fica mais alto e a barra volta a mudar.
    // A largura do scroll não muda com a barra; descontar a barra sempre dá a mesma conta com ela
    // visível ou não (e o horizontal continua desligado).
    const int bar_width =
        scroll_->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, scroll_);
    const int width = scroll_->width() - bar_width - 2 * kPanelMargin + kSwatchSpacing;
    return std::max(1, width / (kSwatchSize + kSwatchSpacing));
}

bool ColorPaletteWidget::eventFilter(QObject* watched, QEvent* event) {
    // Vários eventos de Resize numa só passada do layout (janela, aba, scrollbar) não podem
    // reconstruir a grade cada um: coalesce num Refresh por turno do event loop.
    if (event->type() == QEvent::Resize && watched == scroll_->viewport() &&
        ColumnsThatFit() != columns_ && !refresh_queued_) {
        refresh_queued_ = true;
        QMetaObject::invokeMethod(this, [this]() {
            refresh_queued_ = false;
            Refresh();
        }, Qt::QueuedConnection);
    }
    return QWidget::eventFilter(watched, event);
}

void ColorPaletteWidget::Refresh() {
    columns_ = ColumnsThatFit();
    FillGrid(recent_grid_, store_.Settings().palette.recent_colors);
    FillGrid(palette_grid_, store_.Settings().palette.image_palette);
    RefreshNamedPalettes();
}

int ColorPaletteWidget::SelectedPaletteIndex() const noexcept {
    if (!named_combo_ || named_combo_->currentIndex() < 0) {
        return -1;
    }
    const auto& palettes = store_.Palettes().palettes;
    const int index = named_combo_->currentIndex();
    return index >= 0 && static_cast<size_t>(index) < palettes.size() ? index : -1;
}

void ColorPaletteWidget::RefreshNamedPalettes() {
    const auto& palettes = store_.Palettes().palettes;
    const QSignalBlocker block(named_combo_);
    const int keep = named_combo_->currentIndex();
    named_combo_->clear();
    for (const PaletteAsset& palette : palettes) {
        named_combo_->addItem(QString::fromStdString(palette.name));
    }
    if (!palettes.empty()) {
        named_combo_->setCurrentIndex(std::clamp(keep, 0, static_cast<int>(palettes.size()) - 1));
    }
    const bool has = !palettes.empty();
    for (QPushButton* button : {btn_rename_palette_, btn_tags_palette_, btn_delete_palette_,
                                btn_export_palette_}) {
        button->setEnabled(has);
    }
    FillNamedGrid();
}

void ColorPaletteWidget::FillNamedGrid() {
    ClearGrid(named_grid_);
    const int index = SelectedPaletteIndex();
    if (index < 0) {
        return;
    }
    FillGrid(named_grid_, store_.Palettes().palettes[static_cast<size_t>(index)].colors);
}

void ColorPaletteWidget::NewNamedPalette() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, UiText::tr("Nova paleta"), UiText::tr("Nome da paleta:"),
                                               QLineEdit::Normal, UiText::tr("Minha paleta"), &ok);
    if (!ok || name.trimmed().isEmpty()) {
        return;
    }
    PaletteLibrary library = store_.Palettes();
    PaletteAsset asset;
    asset.name = name.trimmed().toStdString();
    asset.id = UniquePaletteAssetId(library, asset.name);
    if (!store_.Settings().palette.image_palette.empty()) {
        asset.colors = store_.Settings().palette.image_palette;
    } else {
        asset.colors = store_.Settings().palette.recent_colors;
    }
    SanitizePaletteAsset(asset);
    library.palettes.push_back(std::move(asset));
    store_.UpdatePaletteLibrary(library);
    const QSignalBlocker block(named_combo_);
    named_combo_->setCurrentIndex(named_combo_->count() - 1);
    FillNamedGrid();
}

void ColorPaletteWidget::RenameNamedPalette() {
    const int index = SelectedPaletteIndex();
    if (index < 0) {
        return;
    }
    PaletteLibrary library = store_.Palettes();
    PaletteAsset& palette = library.palettes[static_cast<size_t>(index)];
    bool ok = false;
    const QString name = QInputDialog::getText(this, UiText::tr("Renomear paleta"),
                                               UiText::tr("Nome da paleta:"), QLineEdit::Normal,
                                               QString::fromStdString(palette.name), &ok);
    if (!ok || name.trimmed().isEmpty()) {
        return;
    }
    palette.name = name.trimmed().toStdString();
    SanitizePaletteAsset(palette);
    store_.UpdatePaletteLibrary(library);
}

void ColorPaletteWidget::EditNamedPaletteTags() {
    const int index = SelectedPaletteIndex();
    if (index < 0) {
        return;
    }
    PaletteLibrary library = store_.Palettes();
    PaletteAsset& palette = library.palettes[static_cast<size_t>(index)];
    bool ok = false;
    const QString tags = QInputDialog::getText(
        this, UiText::tr("Tags da paleta"), UiText::tr("Tags (separadas por vírgula):"),
        QLineEdit::Normal, QString::fromStdString(JoinBrushTags(palette.tags)), &ok);
    if (!ok) {
        return;
    }
    palette.tags = ParseBrushTags(tags.toStdString());
    SanitizePaletteAsset(palette);
    store_.UpdatePaletteLibrary(library);
}

void ColorPaletteWidget::DeleteNamedPalette() {
    const int index = SelectedPaletteIndex();
    if (index < 0) {
        return;
    }
    PaletteLibrary library = store_.Palettes();
    const QString name = QString::fromStdString(library.palettes[static_cast<size_t>(index)].name);
    if (QMessageBox::question(this, UiText::tr("Excluir paleta"),
                              UiText::tr("Excluir a paleta \"%1\"?").arg(name)) != QMessageBox::Yes) {
        return;
    }
    library.palettes.erase(library.palettes.begin() + index);
    store_.UpdatePaletteLibrary(library);
}

void ColorPaletteWidget::ImportNamedPalette() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar paleta"), {},
        UiText::tr("Paleta DRAW (*.drawpalette);;Todos os arquivos (*)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, UiText::tr("Importar paleta"), UiText::tr("Não foi possível abrir o arquivo."));
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.value("draw_palette").toInt() != 1) {
        QMessageBox::warning(this, UiText::tr("Importar paleta"), UiText::tr("Arquivo de paleta inválido."));
        return;
    }
    PaletteAsset asset;
    asset.name = root.value("name").toString(QFileInfo(path).baseName()).toStdString();
    for (const QJsonValue& tag : root.value("tags").toArray()) {
        asset.tags.push_back(tag.toString().toStdString());
    }
    for (const QJsonValue& value : root.value("colors").toArray()) {
        const QJsonArray rgba = value.toArray();
        if (rgba.size() < 4) {
            continue;
        }
        const int r = rgba[0].toInt();
        const int g = rgba[1].toInt();
        const int b = rgba[2].toInt();
        const int a = rgba[3].toInt();
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || a < 0 || a > 255) {
            continue;
        }
        asset.colors.push_back(Color32(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                                       static_cast<uint8_t>(b), static_cast<uint8_t>(a)));
    }
    SanitizePaletteAsset(asset);
    if (asset.colors.empty()) {
        QMessageBox::warning(this, UiText::tr("Importar paleta"), UiText::tr("A paleta não tem cores."));
        return;
    }
    PaletteLibrary library = store_.Palettes();
    asset.id = UniquePaletteAssetId(library, asset.name.empty() ? "paleta" : asset.name);
    library.palettes.push_back(std::move(asset));
    store_.UpdatePaletteLibrary(library);
    const QSignalBlocker block(named_combo_);
    named_combo_->setCurrentIndex(named_combo_->count() - 1);
    FillNamedGrid();
}

void ColorPaletteWidget::ExportNamedPalette() {
    const int index = SelectedPaletteIndex();
    if (index < 0) {
        return;
    }
    const PaletteAsset& palette = store_.Palettes().palettes[static_cast<size_t>(index)];
    QString path = QFileDialog::getSaveFileName(
        this, UiText::tr("Exportar paleta"),
        QString::fromStdString(palette.name) + ".drawpalette",
        UiText::tr("Paleta DRAW (*.drawpalette)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += ".drawpalette";
    }
    QJsonArray tags;
    for (const std::string& tag : palette.tags) {
        tags.append(QString::fromStdString(tag));
    }
    QJsonArray colors;
    for (const Color32& c : palette.colors) {
        colors.append(QJsonArray{c.r, c.g, c.b, c.a});
    }
    const QJsonObject root{{"draw_palette", 1}, {"name", QString::fromStdString(palette.name)},
                           {"tags", tags}, {"colors", colors}};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson()) < 0 || !file.commit()) {
        QMessageBox::warning(this, UiText::tr("Exportar paleta"), UiText::tr("Não foi possível gravar o arquivo."));
    }
}

} // namespace Draw
