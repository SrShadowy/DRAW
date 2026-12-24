#include "reference_window.h"
#include "reference_window_io.hpp"
#include "ui_reference_window.h"

#include "../../io/zip_reader.hpp"
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QPushButton>
#include <QStringList>
#include <QUrl>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using Draw::ReferenceBoard;

namespace {

constexpr const char* kImageFilter =
    "Imagens (*.png *.jpg *.jpeg *.bmp *.ppm *.webp *.gif *.kra *.ora);;"
    "Todos os arquivos (*)";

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

QImage LoadImageFile(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("kra") || suffix == QStringLiteral("ora")) {
        return LoadArchiveImage(path);
    }
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return reader.read();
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
    ui->imageView->installEventFilter(this);
    ConnectButtons();
    RefreshRemoveButton();
}

reference_window::~reference_window()
{
    delete ui;
}

void reference_window::ConnectButtons()
{
    connect(ui->btnOpen, &QPushButton::clicked, this, &reference_window::OpenImages);
    connect(ui->btnPaste, &QPushButton::clicked, this, &reference_window::PasteFromClipboard);
    connect(ui->btnZoomOut, &QPushButton::clicked, this,
            [this]() { ZoomAt(ViewCenter(), 1 / kZoomStep); });
    connect(ui->btnZoomIn, &QPushButton::clicked, this,
            [this]() { ZoomAt(ViewCenter(), kZoomStep); });
    connect(ui->btnFit, &QPushButton::clicked, this, &reference_window::FitToView);
    connect(ui->btnActualSize, &QPushButton::clicked, this, &reference_window::ResetViewToActualSize);
    connect(ui->btnRotateCcw, &QPushButton::clicked, this,
            [this]() { RotateSelectedOrBoard(-kRotationStepDeg); });
    connect(ui->btnRotateCw, &QPushButton::clicked, this,
            [this]() { RotateSelectedOrBoard(kRotationStepDeg); });
    connect(ui->btnPick, &QPushButton::toggled, this, &reference_window::SetPickMode);
    connect(ui->btnRemove, &QPushButton::clicked, this, &reference_window::RemoveSelectedImage);
    connect(ui->btnClose, &QPushButton::clicked, this, &QWidget::close);
}

void reference_window::OpenImages()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Imagens de referência"), {}, QString::fromUtf8(kImageFilter));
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
    RefreshRemoveButton();
    update();
}

void reference_window::AddImage(const QImage &image, std::optional<QPointF> at)
{
    if (image.isNull()) {
        return;
    }
    const auto index = board_.Add(image, at ? *at : PlacementForNewImage());
    if (!index) {
        return;
    }
    selected_ = static_cast<int>(*index);
    RefreshRemoveButton();
    update();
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
    RefreshRemoveButton();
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
    RefreshRemoveButton();
    update();
}

void reference_window::MoveImage(size_t index, const QPointF &delta_board)
{
    board_.Move(index, delta_board);
    update();
}

void reference_window::ScaleImage(size_t index, double scale)
{
    if (index >= board_.Count()) {
        return;
    }
    board_.Scale(index, scale, board_.At(index).center);
    update();
}

void reference_window::RotateImage(size_t index, double degrees)
{
    board_.Rotate(index, degrees);
    update();
}

void reference_window::RemoveSelectedImage()
{
    if (selected_ < 0) {
        return;
    }
    board_.Remove(static_cast<size_t>(selected_));
    selected_ = -1;
    RefreshRemoveButton();
    update();
}

void reference_window::RefreshRemoveButton()
{
    ui->btnRemove->setEnabled(selected_ >= 0);
}
