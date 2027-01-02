#include "brush_icon_dialog.hpp"
#include "brush_icon_factory.hpp"
#include "brush_icon_pad.hpp"
#include "ui_brush_icon_dialog.h"
#include "../theme/theme.hpp"
#include <QBuffer>
#include <QColorDialog>
#include <QPushButton>

namespace Draw {

namespace {

constexpr int kListIconPx = 14;   // o tamanho na paleta de pincéis
constexpr int kInkSwatchPx = 16;

QPixmap Shrunk(const QImage& image, int side, qreal ratio) {
    QPixmap small = QPixmap::fromImage(image.scaled(QSize(side, side) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    small.setDevicePixelRatio(ratio);
    return small;
}

} // namespace

BrushIconDialog::BrushIconDialog(const std::vector<uint8_t>& start, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::BrushIconDialog>()) {
    ui_->setupUi(this);
    ui_->sliderWidth->setValue(kBrushIconDefaultPenPx);
    SetInk(Theme::Active().colors.text.primary);

    connect(ui_->sliderWidth, &QSlider::valueChanged, ui_->pad, &BrushIconPad::SetPenWidth);
    connect(ui_->btnEraser, &QPushButton::toggled, ui_->pad, &BrushIconPad::SetErasing);
    connect(ui_->btnInk, &QPushButton::clicked, this, &BrushIconDialog::ChooseInk);
    connect(ui_->btnUndo, &QPushButton::clicked, ui_->pad, &BrushIconPad::Undo);
    connect(ui_->btnClear, &QPushButton::clicked, ui_->pad, &BrushIconPad::Clear);
    connect(ui_->pad, &BrushIconPad::imageChanged, this, &BrushIconDialog::Sync);
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QImage image;
    if (!start.empty() && !image.loadFromData(start.data(), static_cast<int>(start.size()))) {
        image = BrushIconFactory::GetCustomPresetIcon(start).pixmap(kBrushIconSidePx).toImage();   // SVG
    }
    ui_->pad->SetImage(image);
}

BrushIconDialog::~BrushIconDialog() = default;

std::vector<uint8_t> BrushIconDialog::PngBytes() const {
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    ui_->pad->Image().save(&buffer, "PNG");
    return {png.begin(), png.end()};
}

void BrushIconDialog::ChooseInk() {
    const QColor chosen = QColorDialog::getColor(ink_, this, tr("Cor do ícone"));
    if (chosen.isValid()) {
        SetInk(chosen);
    }
}

void BrushIconDialog::SetInk(const QColor& ink) {
    ink_ = ink;
    QPixmap swatch(kInkSwatchPx, kInkSwatchPx);
    swatch.fill(ink);
    ui_->btnInk->setIcon(QIcon(swatch));
    ui_->btnEraser->setChecked(false);   // quem escolhe cor quer pintar
    ui_->pad->SetInk(ink);
}

void BrushIconDialog::Sync() {
    const QImage& image = ui_->pad->Image();
    ui_->labelListSize->setPixmap(Shrunk(image, kListIconPx, devicePixelRatioF()));
    ui_->labelBarSize->setPixmap(Shrunk(image, Theme::Active().metrics.panel.strip_icon_size_px, devicePixelRatioF()));
    const bool blank = ui_->pad->IsBlank();
    ui_->btnUndo->setEnabled(ui_->pad->CanUndo());
    ui_->btnClear->setEnabled(!blank);
    ui_->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(!blank);
}

} // namespace Draw
