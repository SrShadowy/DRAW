#include "reference_window.h"
#include "reference_window_io.hpp"
#include "reference_arrange.hpp"
#include "reference_library_dialog.hpp"
#include "ui_reference_window.h"

#include "../../io/zip_reader.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../../io/background_save.hpp"
#include "../common/ui_text.hpp"
#include "../references/reference_desk.hpp"
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using Draw::ReferenceBoard;

namespace {

constexpr const char* kImageFilter =
    DRAW_UI_TEXT("Draw::UiText", "Imagens (*.png *.jpg *.jpeg *.bmp *.ppm *.webp *.gif *.kra *.ora);;"
    "Todos os arquivos (*)");

} // namespace

namespace ReferenceWindowIo {
namespace {

// .kra/.ora são zip com a imagem achatada em mergedimage.png (ou preview.png no .kra).
QImage LoadArchiveImage(const QString& path) {
    std::ifstream file(path.toStdString(), std::ios::binary);
    if (!file) {
        return {};
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    if (bytes.empty()) {
        return {};
    }
    Draw::ZipArchive archive;
    std::string error;
    if (!archive.Load(std::move(bytes), error)) {
        return {};
    }
    static const char* const kCandidates[] = {"mergedimage.png", "preview.png"};
    for (const char* candidate : kCandidates) {
        for (const Draw::ZipEntry& entry : archive.Entries()) {
            if (QString::fromStdString(entry.name)
                    .compare(QLatin1String(candidate), Qt::CaseInsensitive) != 0) {
                continue;
            }
            std::vector<uint8_t> out;
            if (!archive.Extract(entry, out, error) || out.empty()) {
                continue;
            }
            QImage image = QImage::fromData(out.data(), static_cast<int>(out.size()), "PNG");
            if (!image.isNull()) {
                return image;
            }
        }
    }
    return {};
}

} // namespace

namespace {

QImage ReadImageFile(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("kra") || suffix == QStringLiteral("ora")) {
        return LoadArchiveImage(path);
    }
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return reader.read();
}

} // namespace

QImage LoadImageFile(const QString& path) {
    QImage image = ReadImageFile(path);
    if (!image.isNull()) {
        image.setText(QLatin1String(Draw::kReferenceNameKey), QFileInfo(path).completeBaseName());
    }
    return image;
}

} // namespace ReferenceWindowIo

namespace {

QList<QImage> ImagesFromMime(const QMimeData* mime) {
    QList<QImage> images;
    if (!mime) {
        return images;
    }
    if (mime->hasImage()) {
        const QImage image = qvariant_cast<QImage>(mime->imageData());
        if (!image.isNull()) {
            images.append(image);
            return images;
        }
        // Anunciou imagem e não entregou (alguns programas de origem): valem os arquivos, se vieram.
    }
    if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            if (!url.isLocalFile()) {
                continue;
            }
            const QImage image = ReferenceWindowIo::LoadImageFile(url.toLocalFile());
            if (!image.isNull()) {
                images.append(image);
            }
        }
    }
    return images;
}

} // namespace

reference_window::reference_window(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::reference_window)
{
    ui->setupUi(this);
    setWindowFlag(Qt::Window, true);
    setAcceptDrops(true);
    ui->imageView->setAcceptDrops(true);
    ui->imageView->setMouseTracking(true);   // a lupa e o cursor acompanham sem botão apertado
    ui->imageView->setAttribute(Qt::WA_OpaquePaintEvent);   // não faz o desenho embaixo repintar
    ui->imageView->setProperty(Draw::kReferenceKeysProperty, true);
    ui->imageView->installEventFilter(this);
    save_timer_.setSingleShot(true);
    save_timer_.setInterval(kSaveDelayMs);
    connect(&save_timer_, &QTimer::timeout, this, &reference_window::SaveNow);
    item_bar_ = new Draw::ReferenceItemBar(
        ui->imageView, [this](Draw::ReferenceAction action) { Act(action); },
        [this](const QColor &color) {
            emit colorPicked(Draw::Color32(static_cast<uint8_t>(color.red()), static_cast<uint8_t>(color.green()),
                                           static_cast<uint8_t>(color.blue())));
        });
    BuildTabs();
    DressButtons();
    ConnectButtons();
    RefreshButtons();
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    references_folder_ = data.filePath(QStringLiteral("references"));
}

void reference_window::BoardChanged()
{
    if (store_) {
        save_timer_.start();
    }
    RepaintBoard();
}

reference_window::~reference_window()
{
    if (save_timer_.isActive()) {
        SaveNow();
    }
    // As imagens são gravadas pelo Qt em outra linha: o programa não pode fechá-lo no meio disso.
    Draw::BackgroundSave::Shared().Wait();
    delete ui;
}

void reference_window::OpenLibrary()
{
    // Sem bloquear as outras janelas: é delas que o arrasto precisa para ter onde soltar.
    if (!library_) {
        library_ = new Draw::ReferenceLibraryDialog(references_folder_,
                                                    [this](const QImage &image) { AddImage(image); }, this);
        library_->setAttribute(Qt::WA_DeleteOnClose);
    }
    library_->show();
    library_->raise();
    library_->activateWindow();
}

void reference_window::OpenImages()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, Draw::UiText::tr("Imagens de referência"), {}, Draw::UiText::tr(kImageFilter));
    QList<QImage> images;
    for (const QString& path : paths) {
        const QImage image = ReferenceWindowIo::LoadImageFile(path);
        if (!image.isNull()) {
            images.append(image);
        }
    }
    AddImages(images);
}

void reference_window::PasteFromClipboard()
{
    AddImages(ImagesFromMime(QGuiApplication::clipboard()->mimeData()));
}

void reference_window::DropMimeData(const QMimeData *mime, const QPointF &view_pos)
{
    AddImages(ImagesFromMime(mime), BoardPointAt(view_pos));
}

void reference_window::SetImage(const QImage &image)
{
    board_ = ReferenceBoard{};
    undo_.Clear();
    selected_ = -1;
    zoom_ = 1;
    rotation_deg_ = 0;
    pan_ = QPointF();
    if (!image.isNull()) {
        const auto index = board_.Add(image, QPointF());
        if (index) {
            selected_ = static_cast<int>(*index);
        }
    }
    RefreshButtons();
    BoardChanged();
}

void reference_window::AddImage(const QImage &image, std::optional<QPointF> at)
{
    if (image.isNull()) {
        return;
    }
    undo_.Keep(board_);
    const auto index = board_.Add(image, at ? *at : PlacementForNewImage());
    if (!index) {
        return;
    }
    selected_ = static_cast<int>(*index);
    RefreshButtons();
    BoardChanged();
}

void reference_window::AddImages(const QList<QImage> &images, std::optional<QPointF> at)
{
    QList<QImage> valid;
    for (const QImage& image : images) {
        if (!image.isNull()) {
            valid.append(image);
        }
    }
    if (valid.isEmpty()) {
        return;
    }
    if (valid.size() == 1) {
        AddImage(valid.first(), at);
        return;
    }

    // Lote (abrir vários arquivos): entra em fila, centrado na vista, e o quadro se ajusta no fim.
    undo_.Keep(board_);
    double total = 0;
    for (const QImage& image : valid) {
        total += static_cast<double>(image.width()) + kImageGap;
    }
    const QPointF center = at ? *at : BoardPointAt(ViewCenter());
    double x = center.x() - total / 2;
    int last = -1;
    for (const QImage& image : valid) {
        const double width = static_cast<double>(image.width());
        const auto index = board_.Add(image, QPointF(x + width / 2, center.y()));
        if (index) {
            last = static_cast<int>(*index);
        }
        x += width + kImageGap;
    }
    if (last < 0) {
        return;
    }
    selected_ = last;
    RefreshButtons();
    FitToView();
}

void reference_window::SelectImage(int index)
{
    if (index < -1 || index >= static_cast<int>(board_.Count())) {
        return;
    }
    if (index >= 0) {
        selected_ = static_cast<int>(board_.BringToFront(static_cast<size_t>(index)));
    } else {
        selected_ = -1;
    }
    RefreshButtons();
    BoardChanged();
}

void reference_window::MoveImage(size_t index, const QPointF &delta_board)
{
    board_.Move(index, delta_board);
    BoardChanged();
}

void reference_window::ScaleImage(size_t index, double scale)
{
    if (index >= board_.Count()) {
        return;
    }
    board_.Scale(index, scale, board_.At(index).center);
    BoardChanged();
}

void reference_window::RotateImage(size_t index, double degrees)
{
    board_.Rotate(index, degrees);
    BoardChanged();
}

void reference_window::RemoveSelectedImage()
{
    if (selected_ < 0) {
        return;
    }
    undo_.Keep(board_);
    board_.Remove(static_cast<size_t>(selected_));
    selected_ = -1;
    RefreshButtons();
    BoardChanged();
}

void reference_window::ArrangeImages()
{
    if (board_.Empty()) {
        return;
    }
    undo_.Keep(board_);
    const QSize view = ImageArea().size();
    Draw::ArrangeReferences(board_, static_cast<double>(view.width()) / std::max(1, view.height()));
    rotation_deg_ = 0;
    SelectImage(-1);
    FitToView();
}

void reference_window::Undo()
{
    StepHistory(true);
}

void reference_window::Redo()
{
    StepHistory(false);
}

void reference_window::StepHistory(bool back)
{
    ForgetGestures();
    if (back ? undo_.Undo(board_) : undo_.Redo(board_)) {
        selected_ = -1;   // a ordem das imagens pode ser outra
        RefreshButtons();
        BoardChanged();
    }
}
