#include "texture_library_dialog.hpp"
#include "assets_pack_ui.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../brush/brush_preset.hpp"
#include "../../brush/brush_texture_generators.hpp"
#include "../../io/library_asset_id.hpp"
#include "../common/ui_text.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "brush_texture_qt.hpp"
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QPixmap>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <filesystem>

namespace Draw {

namespace {

constexpr int kThumbPx = 48;

QIcon MaskIcon(const TextureAsset& asset) {
    if (!asset.HasMask()) {
        return {};
    }
    const int width = asset.mask->Width();
    const int height = asset.mask->Height();
    const std::vector<uint8_t>& mask = asset.mask->Mask();
    QImage image(width, height, QImage::Format_Grayscale8);
    for (int y = 0; y < height; ++y) {
        std::copy_n(mask.data() + static_cast<size_t>(y) * width, width, image.scanLine(y));
    }
    return QIcon(QPixmap::fromImage(image.scaled(kThumbPx, kThumbPx, Qt::KeepAspectRatio,
                                                 Qt::SmoothTransformation)));
}

} // namespace

TextureLibraryDialog::TextureLibraryDialog(QWidget* parent, UseCallback on_use)
    : QDialog(parent), on_use_(std::move(on_use)) {
    setWindowTitle(UiText::tr("Biblioteca de Texturas"));
    resize(520, 420);
    auto* layout = new QVBoxLayout(this);
    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("textureList"));
    list_->setIconSize(QSize(kThumbPx, kThumbPx));
    layout->addWidget(list_, 1);

    auto* fields = new QHBoxLayout();
    fields->addWidget(new QLabel(UiText::tr("Nome:"), this));
    edit_name_ = new QLineEdit(this);
    edit_name_->setObjectName(QStringLiteral("textureName"));
    fields->addWidget(edit_name_, 1);
    fields->addWidget(new QLabel(UiText::tr("Tags:"), this));
    edit_tags_ = new QLineEdit(this);
    edit_tags_->setObjectName(QStringLiteral("textureTags"));
    fields->addWidget(edit_tags_, 2);
    layout->addLayout(fields);

    auto* buttons = new QHBoxLayout();
    btn_import_ = new QPushButton(UiText::tr("Importar Imagem..."), this);
    btn_import_->setObjectName(QStringLiteral("textureImport"));
    btn_save_ = new QPushButton(UiText::tr("Salvar"), this);
    btn_save_->setObjectName(QStringLiteral("textureSave"));
    btn_delete_ = new QPushButton(UiText::tr("Excluir"), this);
    btn_delete_->setObjectName(QStringLiteral("textureDelete"));
    btn_export_ = new QPushButton(UiText::tr("Exportar..."), this);
    btn_export_->setObjectName(QStringLiteral("textureExport"));
    btn_use_ = new QPushButton(UiText::tr("Usar neste pincel"), this);
    btn_use_->setObjectName(QStringLiteral("textureUse"));
    btn_close_ = new QPushButton(UiText::tr("Fechar"), this);
    btn_close_->setObjectName(QStringLiteral("textureClose"));
    for (QPushButton* button : {btn_import_, btn_save_, btn_delete_, btn_export_, btn_use_, btn_close_}) {
        buttons->addWidget(button);
    }
    layout->addLayout(buttons);

    connect(btn_import_, &QPushButton::clicked, this, &TextureLibraryDialog::ImportInteractive);
    connect(btn_save_, &QPushButton::clicked, this, &TextureLibraryDialog::SaveSelection);
    connect(btn_delete_, &QPushButton::clicked, this, &TextureLibraryDialog::DeleteSelection);
    connect(btn_export_, &QPushButton::clicked, this, &TextureLibraryDialog::ExportSelection);
    connect(btn_use_, &QPushButton::clicked, this, &TextureLibraryDialog::UseSelection);
    connect(btn_close_, &QPushButton::clicked, this, &QDialog::accept);
    connect(list_, &QListWidget::currentRowChanged, this, [this](int) { LoadSelection(); });
    if (!on_use_) {
        btn_use_->hide();
    }
    Reload();
}

std::string TextureLibraryDialog::StoreDirectory() const {
    std::filesystem::path dir(BrushManager::ConfigDirectory());
    dir /= kTextureStoreFolder;
    return dir.string();
}

void TextureLibraryDialog::Reload() {
    textures_ = LoadTextureStore(StoreDirectory());
    RefreshList();
}

void TextureLibraryDialog::RefreshList() {
    const int keep = SelectedIndex();
    list_->clear();
    for (const TextureAsset& asset : textures_) {
        auto* item = new QListWidgetItem(MaskIcon(asset), QString::fromStdString(asset.name));
        if (!asset.tags.empty()) {
            item->setToolTip(QString::fromStdString(JoinBrushTags(asset.tags)));
        }
        list_->addItem(item);
    }
    if (!textures_.empty()) {
        list_->setCurrentRow(std::clamp(keep, 0, static_cast<int>(textures_.size()) - 1));
    } else {
        LoadSelection();
    }
    const bool has = !textures_.empty();
    btn_save_->setEnabled(has);
    btn_delete_->setEnabled(has);
    btn_export_->setEnabled(has);
    if (btn_use_->isVisible()) {
        btn_use_->setEnabled(has);
    }
}

int TextureLibraryDialog::SelectedIndex() const {
    const int row = list_->currentRow();
    return row >= 0 && static_cast<size_t>(row) < textures_.size() ? row : -1;
}

void TextureLibraryDialog::LoadSelection() {
    const int index = SelectedIndex();
    const bool has = index >= 0;
    edit_name_->setEnabled(has);
    edit_tags_->setEnabled(has);
    if (!has) {
        edit_name_->clear();
        edit_tags_->clear();
        return;
    }
    const TextureAsset& asset = textures_[static_cast<size_t>(index)];
    edit_name_->setText(QString::fromStdString(asset.name));
    edit_tags_->setText(QString::fromStdString(JoinBrushTags(asset.tags)));
}

void TextureLibraryDialog::SaveSelection() {
    const int index = SelectedIndex();
    if (index < 0) {
        return;
    }
    TextureAsset asset = textures_[static_cast<size_t>(index)];
    const QString name = edit_name_->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, UiText::tr("Biblioteca de Texturas"), UiText::tr("O nome não pode ficar vazio."));
        return;
    }
    asset.name = name.toStdString();
    asset.tags = ParseBrushTags(edit_tags_->text().toStdString());
    SanitizeTextureAsset(asset);
    if (!SaveTextureAsset(StoreDirectory(), asset)) {
        QMessageBox::warning(this, UiText::tr("Biblioteca de Texturas"),
                             UiText::tr("Não foi possível gravar a textura."));
        return;
    }
    textures_[static_cast<size_t>(index)] = std::move(asset);
    RefreshList();
}

void TextureLibraryDialog::DeleteSelection() {
    const int index = SelectedIndex();
    if (index < 0) {
        return;
    }
    const TextureAsset& asset = textures_[static_cast<size_t>(index)];
    if (QMessageBox::question(this, UiText::tr("Excluir textura"),
                              UiText::tr("Excluir a textura \"%1\" da biblioteca?").arg(QString::fromStdString(asset.name))) !=
        QMessageBox::Yes) {
        return;
    }
    RemoveTextureAsset(StoreDirectory(), asset.id);
    textures_.erase(textures_.begin() + index);
    RefreshList();
}

void TextureLibraryDialog::ExportSelection() {
    const int index = SelectedIndex();
    if (index < 0) {
        return;
    }
    const TextureAsset& asset = textures_[static_cast<size_t>(index)];
    AssetsPack pack;
    pack.textures.push_back(asset);
    ExportAssetsPackInteractive(this, pack, QString::fromStdString(asset.name) + ".drawassets");
}

void TextureLibraryDialog::ImportInteractive() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar textura"), {},
        UiText::tr("Imagens (*.png *.jpg *.jpeg *.bmp);;Todos os arquivos (*)"));
    if (!path.isEmpty()) {
        ImportTextureFile(path);
    }
}

void TextureLibraryDialog::ImportTextureFile(const QString& path) {
    const QImage pattern(path);
    if (pattern.isNull()) {
        QMessageBox::warning(this, UiText::tr("Importar textura"),
                             UiText::tr("Não foi possível abrir a imagem."));
        return;
    }
    const QImage gray = PatternToTextureImage(pattern, PatternAdjust{});
    std::shared_ptr<BrushTip> mask = BrushTipFromQImage(gray, "", kMaxTextureDimension);
    if (!mask) {
        QMessageBox::warning(this, UiText::tr("Importar textura"),
                             UiText::tr("Não foi possível preparar a textura."));
        return;
    }
    TextureAsset asset;
    asset.name = QFileInfo(path).baseName().toStdString();
    if (asset.name.empty()) {
        asset.name = "Textura";
    }
    asset.id = NewLibraryAssetId(asset.name);
    asset.mask = std::move(mask);
    SanitizeTextureAsset(asset);
    if (!SaveTextureAsset(StoreDirectory(), asset)) {
        QMessageBox::warning(this, UiText::tr("Importar textura"),
                             UiText::tr("Não foi possível gravar a textura na biblioteca."));
        return;
    }
    textures_.push_back(std::move(asset));
    RefreshList();
    list_->setCurrentRow(static_cast<int>(textures_.size()) - 1);
}

void TextureLibraryDialog::UseSelection() {
    const int index = SelectedIndex();
    if (index < 0 || !on_use_) {
        return;
    }
    if (!textures_[static_cast<size_t>(index)].HasMask()) {
        QMessageBox::warning(this, UiText::tr("Biblioteca de Texturas"),
                             UiText::tr("A textura não tem máscara."));
        return;
    }
    on_use_(textures_[static_cast<size_t>(index)]);
    accept();
}

} // namespace Draw
