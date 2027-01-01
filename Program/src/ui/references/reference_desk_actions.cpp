// A barrinha e o menu das referências soltas.
#include "reference_card.hpp"
#include "reference_desk.hpp"

#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../dialogs/reference_note_editor.hpp"
#include <utility>
#include <QMenu>
#include <algorithm>

namespace Draw {

namespace {

constexpr double kLinkWidthPx = 260;      // a parte ligada nova, na tela
constexpr double kPinMinPx = 160;
constexpr double kPinMaxPx = 380;
constexpr double kPinGapPx = 16;
constexpr int kPaletteColors = 5;

} // namespace

void ReferenceDesk::RefreshBar() {
    if (!bar_) {
        return;   // mesa ainda sem imagem: os botões nascem com a primeira (EnsureTools)
    }
    if (!shown_ || selected_ < 0 || gesture_ != Gesture::None || carrying_ || note_editor_) {
        bar_->hide();
        return;
    }
    const ReferenceItem& item = cards_[static_cast<size_t>(selected_)]->Item();
    using enum ReferenceAction;
    QList<ReferenceAction> offered{Write, Pin, ToBoard, Remove};
    QList<ReferenceAction> on;
    const auto lit = [&on](ReferenceAction action, bool state) {
        if (state) {
            on.append(action);
        }
    };
    if (!item.IsNote()) {
        offered = {Link, Pin, Detail, Mirror, Gray, Crop, ToBoard, Remove};
        if (!item.crop.isEmpty()) {
            offered.append(Whole);
        }
        if (item.IsLinked()) {
            offered.append({Grid, Line, Overlay});
        }
    }
    lit(Link, item.IsLinked());
    lit(Pin, item.pinned);
    lit(Detail, detail_shown_);
    lit(Mirror, item.mirrored);
    lit(Gray, !item.gray.isNull());
    lit(Crop, mode_ == Mode::Crop);
    lit(Line, mode_ == Mode::Line);
    lit(Grid, item.grid);
    lit(Overlay, item.overlay);
    bar_->Offer(offered, on);
    if (const auto key = std::make_pair(item.Shown().cacheKey(), item.crop); key != palette_of_) {
        palette_of_ = key;
        bar_->SetColors(ReferencePalette(item, kPaletteColors));
    }
    ReferenceBoard one;
    (void)one.Insert(item);
    bar_->PlaceNear(one.Bounds(), canvas_.rect());
}

void ReferenceDesk::Edit(const std::function<void(ReferenceItem&)>& change) {
    desk_->undo.Keep(desk_->board);
    const auto index = static_cast<size_t>(selected_);
    ReferenceItem item = desk_->board.At(index);
    change(item);
    desk_->board.Replace(index, std::move(item));
    Changed();
}

void ReferenceDesk::SetMode(Mode mode) {
    mode_ = mode_ == mode ? Mode::None : mode;
    RefreshBar();
}

void ReferenceDesk::Act(ReferenceAction action) {
    if (selected_ < 0) {
        return;
    }
    switch (action) {
    case ReferenceAction::Link:
        Edit([this](ReferenceItem& item) { ToggleLink(item); });
        break;
    case ReferenceAction::Pin:
        Edit([this](ReferenceItem& item) { TogglePin(item); });
        break;
    case ReferenceAction::ToBoard:
        if (give_back_ && give_back_(cards_[static_cast<size_t>(selected_)]->Item(), std::nullopt)) {
            RemoveSelected();
        }
        break;
    case ReferenceAction::Detail:
        emit detailWanted(!detail_shown_);
        break;
    case ReferenceAction::Mirror:
        Edit([](ReferenceItem& item) { item.mirrored = !item.mirrored; });
        break;
    case ReferenceAction::Gray:
        Edit([](ReferenceItem& item) { SetReferenceGray(item, item.gray.isNull()); });
        break;
    case ReferenceAction::Crop:
        SetMode(Mode::Crop);
        break;
    case ReferenceAction::Whole:
        Edit(&UncropReference);
        break;
    case ReferenceAction::Grid:
        Edit([](ReferenceItem& item) { item.grid = !item.grid; });
        break;
    case ReferenceAction::Line:
        SetMode(Mode::Line);
        break;
    case ReferenceAction::Overlay:
        Edit([](ReferenceItem& item) { item.overlay = !item.overlay; });
        break;
    case ReferenceAction::Write:
        WriteNote();
        break;
    case ReferenceAction::Remove:
        RemoveSelected();
        break;
    default:
        break;   // as do quadro
    }
}

// Liga ao meio do que se vê do desenho: dali a pessoa leva para o lugar certo.
void ReferenceDesk::ToggleLink(ReferenceItem& item) const {
    if (item.IsLinked()) {
        item.link = QRectF();
        item.overlay = false;
        item.grid = false;
        item.lines.clear();
        return;
    }
    const QSizeF size = item.Size();
    const double side = std::min(kLinkWidthPx / size.width(), kLinkWidthPx / size.height()) / canvas_.ViewportZoom();
    const QSizeF area = size * side;
    const QPointF middle = ToCanvas(QPointF(canvas_.width(), canvas_.height()) / 2);
    item.link = QRectF(middle - QPointF(area.width(), area.height()) / 2, area);
}

void ReferenceDesk::TogglePin(ReferenceItem& item) const {
    ReferenceItem shown = cards_[static_cast<size_t>(selected_)]->Item();
    shown.pinned = !shown.pinned;
    shown.inner_zoom = 1;
    shown.inner_at = QPointF();
    if (shown.pinned) {
        const double width = std::clamp(shown.Size().width() * shown.scale, kPinMinPx, kPinMaxPx);
        shown.scale = width / shown.Size().width();
        const QSizeF half = shown.Size() * (shown.scale / 2);
        const double left = half.width() + kPinGapPx;
        const double top = half.height() + kPinGapPx;
        shown.center = QPointF(std::clamp(shown.center.x(), left, std::max(left, canvas_.width() - left)),
                               std::clamp(shown.center.y(), top, std::max(top, canvas_.height() - top)));
    }
    item = FromScreen(std::move(shown));
}

void ReferenceDesk::WriteNote() {
    note_kept_ = false;
    note_editor_ = new ReferenceNoteEditor(
        &canvas_, cards_[static_cast<size_t>(selected_)]->Item(), [this](const QString& text) { SetNoteText(text); },
        [this, index = selected_](const QString& text) {
        note_editor_ = nullptr;
        if (index != selected_ || index < 0 || !Board().At(static_cast<size_t>(index)).IsNote()) {
            Layout();
            return;   // desfizeram ou trocaram de documento no meio
        }
        if (text.isEmpty()) {
            RemoveSelected();
        } else if (text != Board().At(static_cast<size_t>(index)).note) {
            SetNoteText(text);
        }
        Layout();
    });
    Layout();
}

void ReferenceDesk::SetNoteText(const QString& text) {
    if (selected_ < 0 || !Board().At(static_cast<size_t>(selected_)).IsNote()) {
        return;
    }
    if (!std::exchange(note_kept_, true)) {
        desk_->undo.Keep(desk_->board);   // a escrita inteira se desfaz de uma vez
    }
    ReferenceItem item = Board().At(static_cast<size_t>(selected_));
    SetReferenceNote(item, text);
    desk_->board.Replace(static_cast<size_t>(selected_), std::move(item));
    Changed();
}

void ReferenceDesk::RemoveSelected() {
    if (selected_ < 0) {
        return;
    }
    desk_->undo.Keep(desk_->board);
    desk_->board.Remove(static_cast<size_t>(selected_));
    selected_ = -1;
    SetDrawingDot(std::nullopt);
    Changed();
}

void ReferenceDesk::Undo() {
    StepHistory(true);
}

void ReferenceDesk::Redo() {
    StepHistory(false);
}

void ReferenceDesk::StepHistory(bool back) {
    if (!desk_ || gesture_ != Gesture::None) {
        return;
    }
    if (back ? desk_->undo.Undo(desk_->board) : desk_->undo.Redo(desk_->board)) {
        selected_ = -1;
        Changed();
        if (!cards_.empty()) {
            cards_.back()->setFocus();   // quem tinha o teclado pode ter saído; o próximo Ctrl+Z ainda é daqui
        }
    }
}

void ReferenceDesk::SetDetailShown(bool on) {
    detail_shown_ = on;
    RefreshBar();
}

void ReferenceDesk::ShowMenu(size_t index, const QPoint& global) {
    Select(static_cast<int>(index));
    QMenu menu(&canvas_);
    menu.addAction(UiText::tr("Ir até ela"), this, [this]() { LookAt(static_cast<size_t>(selected_)); });
    menu.addAction(UiText::tr("Ver o desenho e as referências"), this, &ReferenceDesk::LookAtAll);
    menu.addAction(UiText::tr("Dar um nome..."), this, &ReferenceDesk::AskName);
    menu.addSeparator();
    menu.addAction(UiText::tr("Desfazer"), this, &ReferenceDesk::Undo)->setEnabled(desk_->undo.CanUndo());
    menu.addAction(UiText::tr("Refazer"), this, &ReferenceDesk::Redo)->setEnabled(desk_->undo.CanRedo());
    if (!Board().At(static_cast<size_t>(selected_)).lines.isEmpty()) {
        menu.addAction(UiText::tr("Apagar as linhas"), this,
                       [this]() { Edit([](ReferenceItem& item) { item.lines.clear(); }); });
    }
    menu.addSeparator();
    menu.addAction(UiText::tr("Esconder as soltas"), this, [this]() { SetShown(false); });
    menu.addAction(UiText::tr("Tirar a imagem"), this, &ReferenceDesk::RemoveSelected);
    menu.exec(global);
}

} // namespace Draw
