// O que se faz com uma referência escolhida no quadro, as notas e os riscos.
#include "reference_window.h"
#include "ui_reference_window.h"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include "reference_note_editor.hpp"
#include <utility>
#include <QPushButton>
#include <QSignalBlocker>

using Draw::ReferenceAction;
using Draw::ReferenceItem;

namespace {

constexpr double kNoteOnScreen = 0.8;    // tamanho da nota nova na tela, seja qual for o zoom
constexpr double kScribblePx = 4;
constexpr int kPaletteColors = 5;

} // namespace

void reference_window::SetMode(Mode mode)
{
    mode_ = mode;
    const QSignalBlocker quiet(ui->btnScribble);
    ui->btnScribble->setChecked(mode == Mode::Scribble);
    RefreshItemBar();
    UpdateHoverCursor();
}

void reference_window::RefreshItemBar()
{
    if (selected_ < 0 || drag_ != Drag::None || pick_mode_ || mode_ == Mode::Scribble || note_editor_) {
        item_bar_->hide();
        return;
    }
    const ReferenceItem &item = board_.At(static_cast<size_t>(selected_));
    using enum ReferenceAction;
    QList<ReferenceAction> offered;
    QList<ReferenceAction> on;
    if (item.IsNote()) {
        offered = {ToDesk, Write, Front, Remove};
    } else {
        offered = {ToDesk, Mirror, Gray, Crop, Front, Remove};
        if (!item.crop.isEmpty()) {
            offered.append(Whole);
        }
        if (item.mirrored) on.append(Mirror);
        if (!item.gray.isNull()) on.append(Gray);
        if (mode_ == Mode::Crop) on.append(Crop);
    }
    if (!desk_) {
        offered.removeOne(ToDesk);
    }
    item_bar_->Offer(offered, on);
    const qint64 seen = item.Shown().cacheKey();
    if (const auto key = std::make_pair(seen, item.crop); key != palette_of_) {   // não refaz a cada zoom
        palette_of_ = key;
        item_bar_->SetColors(Draw::ReferencePalette(item, kPaletteColors));
    }
    QPolygonF corners;
    for (const QPointF &corner : Grips()->corners) {
        corners.append(corner);
    }
    const QRect area = ui->imageView->rect().adjusted(0, 0, 0, ui->toolBar->y() - ui->imageView->height());
    item_bar_->PlaceNear(corners.boundingRect(), area);
}

// Muda a escolhida num passo só do desfazer.
void reference_window::EditSelected(const std::function<void(ReferenceItem &)> &change)
{
    if (selected_ < 0) {
        return;
    }
    undo_.Keep(board_);
    const auto index = static_cast<size_t>(selected_);
    ReferenceItem item = board_.At(index);
    change(item);
    board_.Replace(index, std::move(item));
    RefreshButtons();
    BoardChanged();
}

void reference_window::Act(ReferenceAction action)
{
    if (selected_ < 0) {
        return;
    }
    switch (action) {
    case ReferenceAction::Mirror:
        EditSelected([](ReferenceItem &item) { item.mirrored = !item.mirrored; });
        break;
    case ReferenceAction::Gray:
        EditSelected([](ReferenceItem &item) { Draw::SetReferenceGray(item, item.gray.isNull()); });
        break;
    case ReferenceAction::Crop:
        SetMode(mode_ == Mode::Crop ? Mode::None : Mode::Crop);
        break;
    case ReferenceAction::Whole:
        EditSelected(&Draw::UncropReference);
        break;
    case ReferenceAction::Front:
        SelectImage(selected_);   // escolher já traz para a frente
        break;
    case ReferenceAction::Write:
        WriteNote();
        break;
    case ReferenceAction::ToDesk:
        SendToDesk();
        break;
    case ReferenceAction::Remove:
        RemoveSelectedImage();
        break;
    default:
        break;   // as da mesa
    }
}

void reference_window::AddNote()
{
    undo_.Keep(board_);
    const double scale = kNoteOnScreen / zoom_;
    const auto index = board_.Insert(
        Draw::MakeReferenceNote(Draw::UiText::tr("Escreva aqui"), PlacementForNewImage(), scale));
    SetMode(Mode::None);
    SelectImage(static_cast<int>(*index));
    WriteNote();
}

void reference_window::WriteNote()
{
    if (selected_ < 0 || !board_.At(static_cast<size_t>(selected_)).IsNote()) {
        return;
    }
    note_kept_ = false;
    note_editor_ = new Draw::ReferenceNoteEditor(
        ui->imageView, InView(board_.At(static_cast<size_t>(selected_))),
        [this](const QString &text) { SetNoteText(text); },
        [this, index = selected_](const QString &text) {
        note_editor_ = nullptr;
        if (index != selected_ || index >= static_cast<int>(board_.Count()) || !board_.At(static_cast<size_t>(index)).IsNote()) {
            RepaintBoard();
            return;   // desfizeram ou trocaram de quadro no meio
        }
        if (text.isEmpty()) {
            RemoveSelectedImage();
        } else if (text != board_.At(static_cast<size_t>(index)).note) {
            SetNoteText(text);
        }
        RepaintBoard();
    });
    RepaintBoard();
}

void reference_window::SetNoteText(const QString &text)
{
    if (selected_ < 0 || !board_.At(static_cast<size_t>(selected_)).IsNote()) {
        return;
    }
    if (!std::exchange(note_kept_, true)) {
        undo_.Keep(board_);   // a escrita inteira se desfaz de uma vez
    }
    ReferenceItem item = board_.At(static_cast<size_t>(selected_));
    Draw::SetReferenceNote(item, text);
    board_.Replace(static_cast<size_t>(selected_), std::move(item));
    BoardChanged();
}

void reference_window::StartScribble(const QPointF &pos)
{
    undo_.Keep(board_);
    const Draw::Color32 now = current_color_ ? current_color_() : Draw::Color32();
    const QColor color = current_color_ ? QColor(now.r, now.g, now.b)
                                        : QColor(Draw::Theme::Active().colors.brand.primary_action);
    board_.BeginScribble(color, kScribblePx / zoom_, BoardPointAt(pos));
    drag_ = Drag::Scribble;
}

void reference_window::FinishCrop()
{
    const QRectF part = crop_.normalized().intersected(QRectF(0, 0, 1, 1));
    crop_ = QRectF();
    mode_ = Mode::None;
    if (selected_ >= 0 && part.width() * part.height() > 0) {
        EditSelected([&part](ReferenceItem &item) { Draw::CropReference(item, part); });
    } else {
        RepaintBoard();
    }
}
