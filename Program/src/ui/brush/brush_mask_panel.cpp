#include "brush_mask_panel.hpp"
#include "ui_brush_mask_panel.h"
#include "brush_mask_editor.hpp"
#include "brush_texture_qt.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_params.hpp"

#include <QFileDialog>
#include <QListWidget>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QSize>
#include <algorithm>
#include <span>
#include <utility>

namespace Draw {

namespace {

constexpr int kTipSizes[] = {64, 128, 256, 512};
constexpr int kTextureSizes[] = {128, 256, 512};
// Tiras para a fita (renda, galão): a largura da imagem é o comprimento de uma repetição.
const QSize kRibbonStrips[] = {QSize(256, 64), QSize(512, 128)};
constexpr int kDefaultTipSize = 128;
constexpr int kDefaultTextureSize = 256;
constexpr int kMinBrushPx = 1;
constexpr int kMaxBrushPx = 200;
constexpr int kDefaultBrushPx = 8;
constexpr int kMaxOpacity = 100;
constexpr uint8_t kEmptyMask = 0;
constexpr int kChannelMax = 255;
constexpr int kThumbPx = 56;

QIcon FrameIcon(int w, int h, const std::vector<uint8_t>& mask) {
    QImage image(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        uchar* row = image.scanLine(y);
        for (int x = 0; x < w; ++x) {
            row[x] = static_cast<uchar>(kChannelMax - mask[static_cast<size_t>(y) * w + x]);
        }
    }
    return QIcon(QPixmap::fromImage(image.scaled(kThumbPx, kThumbPx, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

} // namespace

BrushMaskPanel::BrushMaskPanel(QWidget* parent)
    : QWidget(parent), ui_(std::make_unique<Ui::BrushMaskPanel>()) {
    ui_->setupUi(this);
    ui_->spinBrushSize->setRange(kMinBrushPx, kMaxBrushPx);
    ui_->spinBrushSize->setValue(kDefaultBrushPx);
    ui_->spinBrushOpacity->setRange(1, kMaxOpacity);
    ui_->spinBrushOpacity->setValue(kMaxOpacity);
    for (QWidget* w : {static_cast<QWidget*>(ui_->btnPaint), static_cast<QWidget*>(ui_->btnErase)}) {
        connect(static_cast<QAbstractButton*>(w), &QAbstractButton::toggled, this, &BrushMaskPanel::ApplyBrush);
    }
    connect(ui_->spinBrushSize, &QSpinBox::valueChanged, this, &BrushMaskPanel::ApplyBrush);
    connect(ui_->spinBrushOpacity, &QSpinBox::valueChanged, this, &BrushMaskPanel::ApplyBrush);
    connect(ui_->checkMirror, &QCheckBox::toggled, this, &BrushMaskPanel::ApplyBrush);
    connect(ui_->btnNew, &QPushButton::clicked, this, &BrushMaskPanel::OnNew);
    connect(ui_->btnImport, &QPushButton::clicked, this, &BrushMaskPanel::OnImport);
    connect(ui_->btnFromSelection, &QPushButton::clicked, this, &BrushMaskPanel::OnFromSelection);
    connect(ui_->btnRemove, &QPushButton::clicked, this, &BrushMaskPanel::OnRemove);
    connect(ui_->btnInvert, &QPushButton::clicked, ui_->editor, &BrushMaskEditor::Invert);
    connect(ui_->btnClear, &QPushButton::clicked, this, [this]() { ui_->editor->Fill(kEmptyMask); });
    connect(ui_->editor, &BrushMaskEditor::maskChanged, this, [this]() {
        StoreEditorFrame();
        MarkEdited();
    });
    connect(ui_->framesList, &QListWidget::currentRowChanged, this, &BrushMaskPanel::ShowFrame);
    connect(ui_->btnFrameAdd, &QPushButton::clicked, this, &BrushMaskPanel::OnFrameAdd);
    connect(ui_->btnFrameDuplicate, &QPushButton::clicked, this, &BrushMaskPanel::OnFrameDuplicate);
    connect(ui_->btnFrameImport, &QPushButton::clicked, this, &BrushMaskPanel::OnFrameImport);
    connect(ui_->btnFrameRemove, &QPushButton::clicked, this, &BrushMaskPanel::OnFrameRemove);
    SetKind(Kind::Tip);
    ui_->btnFromSelection->setEnabled(false);
    ApplyBrush();
}

BrushMaskPanel::~BrushMaskPanel() = default;

void BrushMaskPanel::SetSelectionSource(BrushSelectionSource source) {
    selection_source_ = std::move(source);
    ui_->btnFromSelection->setEnabled(static_cast<bool>(selection_source_));
}

void BrushMaskPanel::OnFromSelection() {
    if (!selection_source_) {
        return;
    }
    const std::shared_ptr<BrushTip> tip = selection_source_(kind_ == Kind::Texture);
    if (!tip || tip->Width() <= 0 || tip->Height() <= 0) {
        return;
    }
    Frame frame{tip->Width(), tip->Height(), tip->Mask()};
    if (frames_.empty()) {
        frames_.push_back(std::move(frame));
        current_ = 0;
    } else {
        frames_[static_cast<size_t>(current_)] = std::move(frame);
    }
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

BrushMaskEditor* BrushMaskPanel::Editor() const {
    return ui_->editor;
}

void BrushMaskPanel::SetKind(Kind kind) {
    kind_ = kind;
    const bool texture = (kind == Kind::Texture);
    ui_->editor->SetTiled(texture);
    ui_->comboSize->clear();
    const int def = texture ? kDefaultTextureSize : kDefaultTipSize;
    for (int size : texture ? std::span<const int>(kTextureSizes) : std::span<const int>(kTipSizes)) {
        ui_->comboSize->addItem(QString("%1 × %1 px").arg(size), QSize(size, size));
    }
    if (!texture) {
        for (const QSize& strip : kRibbonStrips) {
            ui_->comboSize->addItem(tr("%1 × %2 px (fita)").arg(strip.width()).arg(strip.height()), strip);
        }
    }
    ui_->comboSize->setCurrentIndex(ui_->comboSize->findData(QSize(def, def)));
    ui_->framesBox->setVisible(!texture);   // textura tem um quadro só
    ui_->btnRemove->setText(texture ? tr("Sem textura") : tr("Ponta redonda"));
    ui_->btnRemove->setToolTip(texture ? tr("Tirar a textura do pincel")
                                       : tr("Voltar à ponta redonda padrão (sem imagem)"));
    UpdateInfo();
}

void BrushMaskPanel::Load(const std::shared_ptr<BrushTip>& tip, const std::vector<std::shared_ptr<BrushTip>>& frames) {
    frames_.clear();
    const auto add = [this](const std::shared_ptr<BrushTip>& t) {
        if (t && t->Width() > 0 && t->Height() > 0) {
            frames_.push_back({t->Width(), t->Height(), t->Mask()});
        }
    };
    if (frames.size() > 1) {
        for (const auto& frame : frames) {
            add(frame);
        }
    } else {
        add(tip);
    }
    ShowFrame(0);
    RefreshFrameList();
    edited_ = false;
    UpdateInfo();
}

std::shared_ptr<BrushTip> BrushMaskPanel::CurrentTip(const std::string& name) const {
    if (frames_.empty()) {
        return nullptr;
    }
    const Frame& first = frames_.front();
    return BrushTip::FromMask(first.width, first.height, first.mask, name);
}

std::vector<std::shared_ptr<BrushTip>> BrushMaskPanel::CurrentFrames(const std::string& name) const {
    std::vector<std::shared_ptr<BrushTip>> out;
    if (frames_.size() < 2) {
        return out;
    }
    for (size_t i = 0; i < frames_.size(); ++i) {
        const Frame& f = frames_[i];
        out.push_back(BrushTip::FromMask(f.width, f.height, f.mask, name + " " + std::to_string(i + 1)));
    }
    return out;
}

void BrushMaskPanel::StoreEditorFrame() {
    const BrushMaskEditor* editor = ui_->editor;
    if (!editor->HasMask() || current_ < 0 || current_ >= FrameCount()) {
        return;
    }
    frames_[static_cast<size_t>(current_)] = {editor->MaskWidth(), editor->MaskHeight(), editor->Mask()};
    if (QListWidgetItem* item = ui_->framesList->item(current_)) {
        item->setIcon(FrameIcon(editor->MaskWidth(), editor->MaskHeight(), editor->Mask()));
    }
}

void BrushMaskPanel::ShowFrame(int index) {
    if (frames_.empty()) {
        current_ = 0;
        ui_->editor->ClearMask();
        return;
    }
    current_ = std::clamp(index, 0, FrameCount() - 1);
    const Frame& f = frames_[static_cast<size_t>(current_)];
    ui_->editor->SetMask(f.width, f.height, f.mask);
    UpdateInfo();
}

void BrushMaskPanel::ReplaceMask(const std::shared_ptr<BrushTip>& tip) {
    frames_.clear();
    if (tip && tip->Width() > 0 && tip->Height() > 0) {
        frames_.push_back({tip->Width(), tip->Height(), tip->Mask()});
    }
    current_ = 0;
    ShowFrame(0);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::ReplaceFrames(const std::vector<std::shared_ptr<BrushTip>>& tips) {
    frames_.clear();
    for (const auto& tip : tips) {
        if (tip && tip->Width() > 0 && tip->Height() > 0) {
            frames_.push_back({tip->Width(), tip->Height(), tip->Mask()});
        }
    }
    current_ = 0;
    ShowFrame(0);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::SelectFrame(int index) {
    ui_->framesList->setCurrentRow(index);
}

void BrushMaskPanel::RefreshFrameList() {
    const QSignalBlocker block(ui_->framesList);
    ui_->framesList->clear();
    for (size_t i = 0; i < frames_.size(); ++i) {
        const Frame& f = frames_[i];
        ui_->framesList->addItem(new QListWidgetItem(FrameIcon(f.width, f.height, f.mask), QString::number(i + 1)));
    }
    ui_->framesList->setCurrentRow(current_);
    const bool many = frames_.size() > 1;
    ui_->btnFrameRemove->setEnabled(many);
    ui_->btnFrameDuplicate->setEnabled(!frames_.empty());
}

void BrushMaskPanel::OnFrameAdd() {
    const QSize pick = ui_->comboSize->currentData().toSize();
    const int width = frames_.empty() ? pick.width() : frames_.front().width;
    const int height = frames_.empty() ? pick.height() : frames_.front().height;
    frames_.push_back({width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height, kEmptyMask)});
    current_ = FrameCount() - 1;
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::OnFrameDuplicate() {
    if (frames_.empty()) {
        return;
    }
    const Frame copy = frames_[static_cast<size_t>(current_)];
    frames_.insert(frames_.begin() + current_ + 1, copy);
    current_ += 1;
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::OnFrameImport() {
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Importar quadros"), {},
                                                            tr("Imagens (*.png *.jpg *.jpeg *.bmp);;Todos (*)"));
    for (const QString& path : paths) {
        if (std::shared_ptr<BrushTip> tip = BrushTipFromImageFile(path.toStdString())) {
            frames_.push_back({tip->Width(), tip->Height(), tip->Mask()});
        }
    }
    if (paths.isEmpty()) {
        return;
    }
    current_ = FrameCount() - 1;
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::OnFrameRemove() {
    if (frames_.size() < 2) {
        return;
    }
    frames_.erase(frames_.begin() + current_);
    current_ = std::min(current_, FrameCount() - 1);
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::ApplyBrush() {
    ui_->editor->SetBrush(ui_->spinBrushSize->value(), ui_->spinBrushOpacity->value(),
                          ui_->btnErase->isChecked(), ui_->checkMirror->isChecked());
}

void BrushMaskPanel::OnNew() {
    const QSize size = ui_->comboSize->currentData().toSize();
    frames_ = {{size.width(), size.height(),
                std::vector<uint8_t>(static_cast<size_t>(size.width()) * size.height(), kEmptyMask)}};
    ShowFrame(0);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::OnImport() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Importar imagem"), {},
                                                      tr("Imagens (*.png *.jpg *.jpeg *.bmp);;Todos (*)"));
    if (path.isEmpty()) {
        return;
    }
    // Textura passa pelo mesmo tratamento do "Importar Textura" (cinza = 255 − máscara).
    std::shared_ptr<BrushTip> tip = (kind_ == Kind::Texture)
        ? BrushTipFromQImage(PatternToTextureImage(QImage(path), PatternAdjust{}), "", kMaxTextureDimension)
        : BrushTipFromImageFile(path.toStdString());
    if (!tip) {
        QMessageBox::warning(this, tr("Importar imagem"), tr("Não foi possível ler a imagem:\n") + path);
        return;
    }
    // Substitui o quadro selecionado (ou cria o primeiro).
    const Frame frame{tip->Width(), tip->Height(), tip->Mask()};
    if (frames_.empty()) {
        frames_.push_back(frame);
        current_ = 0;
    } else {
        frames_[static_cast<size_t>(current_)] = frame;
    }
    ShowFrame(current_);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::OnRemove() {
    frames_.clear();
    ShowFrame(0);
    RefreshFrameList();
    MarkEdited();
}

void BrushMaskPanel::MarkEdited() {
    edited_ = true;
    UpdateInfo();
    emit maskChanged();
}

void BrushMaskPanel::UpdateInfo() {
    const BrushMaskEditor* editor = ui_->editor;
    const bool has = editor->HasMask();
    for (QWidget* w : {static_cast<QWidget*>(ui_->btnInvert), static_cast<QWidget*>(ui_->btnClear),
                       static_cast<QWidget*>(ui_->btnRemove)}) {
        w->setEnabled(has);
    }
    if (!has) {
        ui_->labelInfo->setText(kind_ == Kind::Texture ? tr("Sem textura.") : tr("Ponta redonda padrão (sem imagem)."));
        return;
    }
    QString info = QString("%1 × %2 px").arg(editor->MaskWidth()).arg(editor->MaskHeight());
    if (frames_.size() > 1) {
        info += tr(" — quadro %1 de %2").arg(current_ + 1).arg(frames_.size());
    }
    if (kind_ == Kind::Texture) {
        info += tr(" — a textura se repete: pinte nas bordas para ver a emenda.");
    }
    ui_->labelInfo->setText(info);
}

} // namespace Draw
