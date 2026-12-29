#include "reference_library_dialog.hpp"
#include "reference_window_io.hpp"
#include "../../brush/brush_preset.hpp"
#include "../../io/library_asset_id.hpp"
#include "../common/ui_text.hpp"

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QUrl>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kThumbPx = 64;

constexpr int kAssetIdRole = Qt::UserRole + 1;

QImage MakeThumbnail(const QImage& source) {
    if (source.isNull()) {
        return {};
    }
    QImage scaled = source.scaled(kReferenceThumbMaxSide, kReferenceThumbMaxSide,
                                  Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return scaled.convertToFormat(QImage::Format_RGBA8888);
}

QImage ThumbnailQImage(const ReferenceAsset& asset) {
    if (!asset.HasThumbnail()) {
        return {};
    }
    QImage view(asset.thumb_width, asset.thumb_height, QImage::Format_RGBA8888);
    const int row_bytes = asset.thumb_width * 4;
    for (int y = 0; y < asset.thumb_height; ++y) {
        std::copy_n(asset.thumbnail_rgba.data() + static_cast<size_t>(y) * row_bytes, row_bytes,
                    view.scanLine(y));
    }
    return view;
}

class ReferenceListWidget : public QListWidget {
public:
    explicit ReferenceListWidget(ReferenceLibraryDialog* owner) : owner_(owner) {}

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        Q_UNUSED(items);
        return owner_->CreateDragMime();
    }

private:
    ReferenceLibraryDialog* owner_;
};

} // namespace

ReferenceLibraryDialog::ReferenceLibraryDialog(const QString& references_dir, OpenCallback on_open,
                                               QWidget* parent)
    : QDialog(parent), references_dir_(references_dir), on_open_(std::move(on_open)) {
    setWindowTitle(UiText::tr("Biblioteca de Referências"));
    resize(560, 460);
    auto* layout = new QVBoxLayout(this);

    auto* filters = new QHBoxLayout();
    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("referenceSearch"));
    search_->setPlaceholderText(UiText::tr("Buscar por nome ou tag"));
    filters->addWidget(search_, 1);
    tag_filter_ = new QComboBox(this);
    tag_filter_->setObjectName(QStringLiteral("referenceTagFilter"));
    filters->addWidget(tag_filter_);
    layout->addLayout(filters);

    list_ = new ReferenceListWidget(this);
    list_->setObjectName(QStringLiteral("referenceList"));
    list_->setIconSize(QSize(kThumbPx, kThumbPx));
    list_->setDragEnabled(true);
    list_->setDragDropMode(QAbstractItemView::DragOnly);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(list_, 1);

    warning_label_ = new QLabel(this);
    warning_label_->setObjectName(QStringLiteral("referenceWarning"));
    warning_label_->setWordWrap(true);
    warning_label_->setStyleSheet(QStringLiteral("color: #c08020;"));
    layout->addWidget(warning_label_);

    auto* fields = new QHBoxLayout();
    fields->addWidget(new QLabel(UiText::tr("Nome:"), this));
    edit_name_ = new QLineEdit(this);
    edit_name_->setObjectName(QStringLiteral("referenceName"));
    fields->addWidget(edit_name_, 1);
    fields->addWidget(new QLabel(UiText::tr("Tags:"), this));
    edit_tags_ = new QLineEdit(this);
    edit_tags_->setObjectName(QStringLiteral("referenceTags"));
    fields->addWidget(edit_tags_, 2);
    layout->addLayout(fields);

    auto* buttons = new QHBoxLayout();
    btn_import_ = new QPushButton(UiText::tr("Importar Imagem..."), this);
    btn_import_->setObjectName(QStringLiteral("referenceImport"));
    btn_save_ = new QPushButton(UiText::tr("Salvar"), this);
    btn_save_->setObjectName(QStringLiteral("referenceSave"));
    btn_delete_ = new QPushButton(UiText::tr("Excluir"), this);
    btn_delete_->setObjectName(QStringLiteral("referenceDelete"));
    btn_open_ = new QPushButton(UiText::tr("Abrir no Quadro"), this);
    btn_open_->setObjectName(QStringLiteral("referenceOpen"));
    btn_close_ = new QPushButton(UiText::tr("Fechar"), this);
    btn_close_->setObjectName(QStringLiteral("referenceClose"));
    for (QPushButton* button : {btn_import_, btn_save_, btn_delete_, btn_open_, btn_close_}) {
        buttons->addWidget(button);
    }
    layout->addLayout(buttons);

    connect(search_, &QLineEdit::textChanged, this, [this]() { RefreshList(); });
    connect(tag_filter_, &QComboBox::currentIndexChanged, this, [this]() { RefreshList(); });
    connect(list_, &QListWidget::currentRowChanged, this, [this](int) { LoadSelection(); });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { OpenSelection(); });
    connect(btn_import_, &QPushButton::clicked, this, &ReferenceLibraryDialog::ImportInteractive);
    connect(btn_save_, &QPushButton::clicked, this, &ReferenceLibraryDialog::SaveSelection);
    connect(btn_delete_, &QPushButton::clicked, this, &ReferenceLibraryDialog::DeleteSelection);
    connect(btn_open_, &QPushButton::clicked, this, &ReferenceLibraryDialog::OpenSelection);
    connect(btn_close_, &QPushButton::clicked, this, &QDialog::accept);
    Reload();
}

void ReferenceLibraryDialog::Reload() {
    assets_ = LoadReferenceStore(StoreDirectory().toStdString());
    FillTagFilter();
    RefreshList();
}

void ReferenceLibraryDialog::FillTagFilter() {
    const QSignalBlocker block(tag_filter_);
    const QString keep = tag_filter_->currentText();
    tag_filter_->clear();
    tag_filter_->addItem(UiText::tr("Todas as tags"));
    std::vector<std::string> tags;
    for (const ReferenceAsset& asset : assets_) {
        for (const std::string& tag : asset.tags) {
            if (std::find(tags.begin(), tags.end(), tag) == tags.end()) {
                tags.push_back(tag);
            }
        }
    }
    std::sort(tags.begin(), tags.end());
    for (const std::string& tag : tags) {
        tag_filter_->addItem(QString::fromStdString(tag));
    }
    const int found = tag_filter_->findText(keep);
    tag_filter_->setCurrentIndex(found >= 0 ? found : 0);
}

bool ReferenceLibraryDialog::PathExists(const ReferenceAsset& asset) const {
    return !asset.path.empty() && QFileInfo::exists(QString::fromStdString(asset.path));
}

QImage ReferenceLibraryDialog::ThumbnailImage(const ReferenceAsset& asset) const {
    return ThumbnailQImage(asset);
}

bool ReferenceLibraryDialog::FilterMatches(const ReferenceAsset& asset) const {
    const QString needle = search_->text().trimmed();
    if (!needle.isEmpty()) {
        const QString haystack = QString::fromStdString(asset.name + " " + JoinBrushTags(asset.tags));
        if (!haystack.contains(needle, Qt::CaseInsensitive)) {
            return false;
        }
    }
    if (tag_filter_ && tag_filter_->currentIndex() > 0) {
        const std::string wanted = tag_filter_->currentText().toStdString();
        if (std::find(asset.tags.begin(), asset.tags.end(), wanted) == asset.tags.end()) {
            return false;
        }
    }
    return true;
}

void ReferenceLibraryDialog::RefreshList() {
    const int keep = SelectedIndex();
    list_->clear();
    int selected_row = -1;
    int row = 0;
    for (int i = 0; i < static_cast<int>(assets_.size()); ++i) {
        const ReferenceAsset& asset = assets_[static_cast<size_t>(i)];
        if (!FilterMatches(asset)) {
            continue;
        }
        const QImage thumb = ThumbnailImage(asset);
        const QIcon icon = thumb.isNull()
                               ? QIcon()
                               : QIcon(QPixmap::fromImage(thumb.scaled(kThumbPx, kThumbPx,
                                                                       Qt::KeepAspectRatio,
                                                                       Qt::SmoothTransformation)));
        QString label = QString::fromStdString(asset.name);
        if (!PathExists(asset)) {
            label += QStringLiteral(" ") + UiText::tr("(arquivo não encontrado)");
        }
        auto* item = new QListWidgetItem(icon, label);
        item->setData(kAssetIdRole, QString::fromStdString(asset.id));
        item->setToolTip(QString::fromStdString(asset.path));
        list_->addItem(item);
        if (i == keep) {
            selected_row = row;
        }
        ++row;
    }
    if (list_->count() > 0) {
        if (selected_row < 0) {
            selected_row = 0;
        }
        list_->setCurrentRow(selected_row);
    } else {
        LoadSelection();
    }
    const bool has = SelectedIndex() >= 0;
    btn_save_->setEnabled(has);
    btn_delete_->setEnabled(has);
    btn_open_->setEnabled(has);
}

int ReferenceLibraryDialog::SelectedIndex() const noexcept {
    if (!list_ || list_->currentItem() == nullptr) {
        return -1;
    }
    const QString id = list_->currentItem()->data(kAssetIdRole).toString();
    for (int i = 0; i < static_cast<int>(assets_.size()); ++i) {
        if (QString::fromStdString(assets_[static_cast<size_t>(i)].id) == id) {
            return i;
        }
    }
    return -1;
}

void ReferenceLibraryDialog::LoadSelection() {
    const int index = SelectedIndex();
    const bool has = index >= 0;
    edit_name_->setEnabled(has);
    edit_tags_->setEnabled(has);
    warning_label_->clear();
    if (!has) {
        edit_name_->clear();
        edit_tags_->clear();
        return;
    }
    const ReferenceAsset& asset = assets_[static_cast<size_t>(index)];
    edit_name_->setText(QString::fromStdString(asset.name));
    edit_tags_->setText(QString::fromStdString(JoinBrushTags(asset.tags)));
    if (!PathExists(asset)) {
        warning_label_->setText(
            UiText::tr("Arquivo não encontrado: %1. A miniatura continua disponível; "
                       "reimporte a imagem para atualizar o caminho.")
                .arg(QString::fromStdString(asset.path)));
        if (!asset.HasThumbnail()) {
            warning_label_->setText(UiText::tr("Arquivo não encontrado: %1. Sem miniatura salva.")
                                        .arg(QString::fromStdString(asset.path)));
        }
    }
}

void ReferenceLibraryDialog::SaveSelection() {
    const int index = SelectedIndex();
    if (index < 0) {
        return;
    }
    ReferenceAsset asset = assets_[static_cast<size_t>(index)];
    const QString name = edit_name_->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, UiText::tr("Biblioteca de Referências"),
                             UiText::tr("O nome não pode ficar vazio."));
        return;
    }
    asset.name = name.toStdString();
    asset.tags = ParseBrushTags(edit_tags_->text().toStdString());
    SanitizeReferenceAsset(asset);
    if (!SaveReferenceAsset(StoreDirectory().toStdString(), asset)) {
        QMessageBox::warning(this, UiText::tr("Biblioteca de Referências"),
                             UiText::tr("Não foi possível gravar a referência."));
        return;
    }
    assets_[static_cast<size_t>(index)] = std::move(asset);
    FillTagFilter();
    RefreshList();
}

void ReferenceLibraryDialog::DeleteSelection() {
    const int index = SelectedIndex();
    if (index < 0) {
        return;
    }
    const ReferenceAsset& asset = assets_[static_cast<size_t>(index)];
    if (QMessageBox::question(
            this, UiText::tr("Excluir referência"),
            UiText::tr("Excluir a referência \"%1\" da biblioteca?")
                .arg(QString::fromStdString(asset.name))) != QMessageBox::Yes) {
        return;
    }
    RemoveReferenceAsset(StoreDirectory().toStdString(), asset.id);
    assets_.erase(assets_.begin() + index);
    FillTagFilter();
    RefreshList();
}

void ReferenceLibraryDialog::ImportInteractive() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar imagem de referência"), {},
        UiText::tr("Imagens (*.png *.jpg *.jpeg *.bmp *.ppm *.webp *.gif *.kra *.ora);;"
                   "Todos os arquivos (*)"));
    if (!path.isEmpty()) {
        ImportPath(path);
    }
}

void ReferenceLibraryDialog::ImportPath(const QString& path) {
    const QImage image = ReferenceWindowIo::LoadImageFile(path);
    if (image.isNull()) {
        QMessageBox::warning(this, UiText::tr("Importar imagem de referência"),
                             UiText::tr("Não foi possível abrir a imagem."));
        return;
    }
    const QImage thumb = MakeThumbnail(image);
    ReferenceAsset asset;
    asset.name = QFileInfo(path).completeBaseName().toStdString();
    if (asset.name.empty()) {
        asset.name = "Referência";
    }
    asset.path = QFileInfo(path).absoluteFilePath().toStdString();
    asset.id = NewLibraryAssetId(asset.name);
    asset.thumb_width = thumb.width();
    asset.thumb_height = thumb.height();
    asset.thumbnail_rgba.assign(thumb.constBits(), thumb.constBits() + thumb.sizeInBytes());
    SanitizeReferenceAsset(asset);
    if (!SaveReferenceAsset(StoreDirectory().toStdString(), asset)) {
        QMessageBox::warning(this, UiText::tr("Importar imagem de referência"),
                             UiText::tr("Não foi possível gravar a referência na biblioteca."));
        return;
    }
    assets_.push_back(std::move(asset));
    FillTagFilter();
    RefreshList();
    list_->setCurrentRow(std::max(0, list_->count() - 1));
}

void ReferenceLibraryDialog::OpenSelection() {
    const int index = SelectedIndex();
    if (index < 0 || !on_open_) {
        return;
    }
    const ReferenceAsset& asset = assets_[static_cast<size_t>(index)];
    if (PathExists(asset)) {
        const QImage image = ReferenceWindowIo::LoadImageFile(QString::fromStdString(asset.path));
        if (!image.isNull()) {
            on_open_(image);
            accept();
            return;
        }
    }
    // Caminho sumido ou imagem ilegível: usa a miniatura salva e avisa em vez de falhar calado.
    const QImage fallback = ThumbnailImage(asset);
    if (!fallback.isNull()) {
        warning_label_->setText(
            UiText::tr("Arquivo não encontrado: %1. Abrindo pela miniatura.")
                .arg(QString::fromStdString(asset.path)));
        on_open_(fallback);
        return;
    }
    QMessageBox::warning(this, UiText::tr("Biblioteca de Referências"),
                         UiText::tr("A referência não tem imagem nem miniatura para abrir."));
}

QMimeData* ReferenceLibraryDialog::CreateDragMime() const {
    auto* mime = new QMimeData();
    const int index = SelectedIndex();
    if (index >= 0) {
        const ReferenceAsset& asset = assets_[static_cast<size_t>(index)];
        if (PathExists(asset)) {
            mime->setUrls({QUrl::fromLocalFile(QString::fromStdString(asset.path))});
        }
    }
    return mime;
}

} // namespace Draw
