#include "reference_desk.hpp"
#include "reference_card.hpp"
#include "reference_link_handle.hpp"

#include "../../core/canvas/canvas.hpp"
#include "../../io/background_save.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../dialogs/reference_note_editor.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <algorithm>

namespace Draw {

namespace {

constexpr double kPutSidePx = 300;
constexpr double kPutAcross = 0.18;       // onde entra: fração da largura do canvas
constexpr int kPutStagger = 5;            // as seguintes saem um pouco do lugar
constexpr double kPutStepPx = 26;
constexpr double kKeepInPx = 40;          // uma fixada nunca some da tela

constexpr double kSeenEnough = 0.45;      // com menos que isto à vista, a ligada vem para a beirada
constexpr size_t kEdgePlaces = 2;
constexpr double kEdgeWidth = 0.26;       // da largura do canvas
constexpr double kEdgeWidthMaxPx = 340;
constexpr double kEdgeHeight = 0.38;
constexpr double kEdgeGapPx = 12;

QString FileOf(const QString& path) {
    const QByteArray name = QFileInfo(path).absoluteFilePath().toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(name, QCryptographicHash::Sha1).toHex()) + QStringLiteral(".json");
}

QRectF BoxOf(const ReferenceItem& shown) {
    ReferenceBoard one;
    (void)one.Insert(shown);
    return one.Bounds();
}

} // namespace

bool OwnsReferenceKey(const QKeyEvent& key) {
    return key.matches(QKeySequence::Undo) || key.matches(QKeySequence::Redo) ||
           key.matches(QKeySequence::Paste) || key.matches(QKeySequence::Delete);
}

ReferenceDesk::ReferenceDesk(CanvasWidget& canvas, QString folder)
    : QObject(&canvas), canvas_(canvas), folder_(std::move(folder)) {
    save_timer_.setSingleShot(true);
    save_timer_.setInterval(kSaveDelayMs);
    connect(&save_timer_, &QTimer::timeout, this, &ReferenceDesk::SaveNow);
    connect(&canvas_, &CanvasWidget::viewportChanged, this, &ReferenceDesk::Layout);
    connect(&canvas_, &CanvasWidget::cursorMoved, this, [this](int x, int y) { PointDrawing(QPointF(x, y)); });
    canvas_.SetReferenceMarks([this](QPainter& painter, const QTransform& to_screen) { PaintMarks(painter, to_screen); });
}

// Só quem usa a mesa paga pelos botões dela.
void ReferenceDesk::EnsureTools() {
    if (bar_) {
        return;
    }
    bar_ = new ReferenceItemBar(
        &canvas_, [this](ReferenceAction action) { Act(action); },
        [this](const QColor& color) {
            emit colorPicked(Color32(static_cast<uint8_t>(color.red()), static_cast<uint8_t>(color.green()),
                                     static_cast<uint8_t>(color.blue())));
        });
    link_move_ = new ReferenceLinkHandle(&canvas_, *this, false);
    link_resize_ = new ReferenceLinkHandle(&canvas_, *this, true);
}

ReferenceDesk::~ReferenceDesk() {
    if (save_timer_.isActive()) {
        SaveNow();
    }
    BackgroundSave::Shared().Wait();   // o PNG é gravado pelo Qt em outra linha
}

const ReferenceBoard& ReferenceDesk::Board() const {
    static const ReferenceBoard kNone;
    return desk_ ? desk_->board : kNone;
}

void ReferenceDesk::Open(const std::shared_ptr<Canvas>& document, const QString& path) {
    if (desk_ && document == document_.lock() && desk_->path == path) {
        return;
    }
    if (save_timer_.isActive()) {
        SaveNow();
    }
    std::erase_if(desks_, [](const auto& entry) { return entry.first.expired(); });
    const bool known = desks_.contains(document);
    desk_ = &desks_[document];
    document_ = document;
    if (path.isEmpty()) {
        desk_->path.clear();
        desk_->store.reset();
    } else if (desk_->path != path) {
        desk_->path = path;
        desk_->store.emplace(folder_, FileOf(path));
        ReferenceView unused;
        // Salvar com outro nome leva a mesa de agora; abrir traz a guardada.
        if (known && !desk_->board.Empty()) {
            SaveNow();
        } else {
            (void)desk_->store->Load(desk_->board, unused);
        }
    }
    gesture_ = Gesture::None;
    mode_ = Mode::None;
    selected_ = -1;
    SyncCards();
    emit changed();
}

void ReferenceDesk::GiveBackUnsaved(Desk& desk) {
    if (desk.store || !give_back_) {
        return;
    }
    while (desk.board.Count() > 0 && give_back_(desk.board.At(0), std::nullopt)) {
        desk.board.Remove(0);
    }
}

void ReferenceDesk::Close(const std::shared_ptr<Canvas>& document) {
    const auto found = desks_.find(document);
    if (found == desks_.end()) {
        return;
    }
    GiveBackUnsaved(found->second);
    if (desk_ == &found->second) {
        SyncCards();   // ainda à vista; quem troca de documento chama o Open
        return;
    }
    desks_.erase(found);
}

void ReferenceDesk::CloseAll() {
    selected_ = -1;
    for (auto& [document, desk] : desks_) {
        GiveBackUnsaved(desk);
    }
    SyncCards();
}

void ReferenceDesk::SaveNow() {
    save_timer_.stop();
    if (!desk_ || !desk_->store) {
        return;
    }
    if (desk_->board.Empty()) {
        ReferenceBoardStore::Erase(folder_, FileOf(desk_->path));
        desk_->store.emplace(folder_, FileOf(desk_->path));
        return;
    }
    desk_->store->Post(desk_->board, {});
}

void ReferenceDesk::Changed() {
    if (desk_->store) {
        save_timer_.start();
    }
    SyncCards();
}

void ReferenceDesk::SyncCards() {
    const size_t wanted = Board().Count();
    const bool different = cards_.size() != wanted;
    while (cards_.size() > wanted) {
        cards_.back()->hide();
        cards_.back()->deleteLater();   // pode ser quem está tratando este clique
        cards_.pop_back();
    }
    if (wanted > 0) {
        EnsureTools();
    }
    while (cards_.size() < wanted) {
        cards_.push_back(new ReferenceCard(&canvas_, *this, cards_.size()));
    }
    for (ReferenceCard* card : cards_) {
        card->raise();
    }
    Layout();
    if (different) {
        emit changed();
    }
}

void ReferenceDesk::Layout() {
    if (!bar_ || Board().Count() != cards_.size()) {
        return;   // no meio de uma troca; o SyncCards chama de novo
    }
    std::vector<ReferenceItem> shown;
    for (size_t i = 0; i < cards_.size(); ++i) {
        shown.push_back(OnScreen(Board().At(i)));
    }
    BringLinkedToEdge(shown);
    for (size_t i = 0; i < cards_.size(); ++i) {
        if (note_editor_ && static_cast<int>(i) == selected_) {
            note_editor_->Follow(shown[i]);
            shown[i].note.clear();   // o texto está no editor, por cima da folha
        }
        if (shown_) {
            cards_[i]->SetTones(canvas_.IsTonesView());
            cards_[i]->Put(shown[i], static_cast<int>(i) == selected_);
        } else {
            cards_[i]->hide();
        }
    }
    const bool linked = shown_ && selected_ >= 0 && Board().At(static_cast<size_t>(selected_)).IsLinked();
    link_move_->setVisible(linked);
    link_resize_->setVisible(linked);
    if (linked) {
        const ReferenceItem& item = Board().At(static_cast<size_t>(selected_));
        const QRectF& link = item.link;
        link_move_->SetName(item.name.isEmpty() ? UiText::tr("Referência") : item.name);
        const QPoint half(ReferenceLinkHandle::kSidePx / 2, ReferenceLinkHandle::kSidePx / 2);
        // Em cima da parte ligada, encostado nela; sem espaço na tela, por dentro.
        const QPoint corner = ToScreen(link.topLeft()).toPoint();
        link_move_->move(corner.x(), std::max(corner.y() - link_move_->height(), 0));
        link_resize_->move(ToScreen(link.bottomRight()).toPoint() - half);
        link_move_->raise();
        link_resize_->raise();
    }
    if (note_editor_) {
        note_editor_->raise();
    }
    RefreshBar();
    canvas_.update();   // as marcas no desenho
}

QPointF ReferenceDesk::ToScreen(const QPointF& canvas_point) const {
    const Vec2 middle(canvas_.width() * 0.5, canvas_.height() * 0.5);
    const Vec2 at = canvas_.CanvasToScreen(Vec2(canvas_point.x(), canvas_point.y()), middle);
    return QPointF(at.x, at.y);
}

QPointF ReferenceDesk::ToCanvas(const QPointF& screen) const {
    const Vec2 at = canvas_.MapScreenToCanvas(screen);
    return QPointF(at.x, at.y);
}

QPointF ReferenceDesk::Local(const QPointF& global) const {
    return canvas_.mapFromGlobal(global);
}

ReferenceItem ReferenceDesk::OnScreen(const ReferenceItem& item) const {
    ReferenceItem shown = item;
    if (item.pinned) {
        const double right = std::max(kKeepInPx, canvas_.width() - kKeepInPx);
        const double low = std::max(kKeepInPx, canvas_.height() - kKeepInPx);
        shown.center = QPointF(std::clamp(item.center.x(), kKeepInPx, right), std::clamp(item.center.y(), kKeepInPx, low));
        return shown;
    }
    shown.center = ToScreen(item.center);
    shown.scale = item.scale * canvas_.ViewportZoom();
    return shown;
}

ReferenceItem ReferenceDesk::FromScreen(ReferenceItem shown) const {
    if (!shown.pinned) {
        shown.center = ToCanvas(shown.center);
        shown.scale /= canvas_.ViewportZoom();
    }
    return shown;
}

void ReferenceDesk::BringLinkedToEdge(std::vector<ReferenceItem>& shown) const {
    const QRectF view = canvas_.rect();
    double top = kEdgeGapPx;
    size_t used = 0;
    for (size_t i = shown.size(); i-- > 0 && used < kEdgePlaces;) {
        ReferenceItem& item = shown[i];
        const bool held = gesture_ != Gesture::None && static_cast<int>(i) == selected_;
        if (!item.IsLinked() || item.pinned || held || !view.contains(ToScreen(item.link.center()))) {
            continue;
        }
        const QRectF box = BoxOf(item);
        const QRectF seen = box.intersected(view);
        if (seen.width() * seen.height() > box.width() * box.height() * kSeenEnough) {
            continue;
        }
        item.rotation_deg = 0;
        const double width = std::min(view.width() * kEdgeWidth, kEdgeWidthMaxPx);
        item.scale = std::min(width / item.Size().width(), view.height() * kEdgeHeight / item.Size().height());
        const QSizeF size = item.Size() * item.scale;
        item.center = QPointF(kEdgeGapPx + size.width() / 2, top + size.height() / 2);
        top += size.height() + kEdgeGapPx;
        ++used;
    }
}

void ReferenceDesk::Select(int index) {
    if (!desk_ || index >= static_cast<int>(desk_->board.Count())) {
        return;
    }
    if (index != selected_) {
        mode_ = Mode::None;
    }
    selected_ = -1;
    if (index >= 0) {
        // O cartão vai junto: quem está com o botão apertado tem de continuar sendo a mesma imagem.
        selected_ = static_cast<int>(desk_->board.BringToFront(static_cast<size_t>(index)));
        std::rotate(cards_.begin() + index, cards_.begin() + index + 1, cards_.end());
        for (size_t i = 0; i < cards_.size(); ++i) {
            cards_[i]->SetIndex(i);
        }
        cards_.back()->raise();
    }
    Layout();
}

void ReferenceDesk::Put(ReferenceItem item) {
    if (!desk_) {
        return;
    }
    const double step = static_cast<double>(desk_->board.Count() % kPutStagger) * kPutStepPx;
    item.pinned = false;
    item.scale = std::min(1.0, kPutSidePx / std::max(item.Size().width(), item.Size().height()));
    item.center = QPointF(canvas_.width() * kPutAcross + step, canvas_.height() * 0.5 + step);
    desk_->undo.Keep(desk_->board);
    if (const auto index = desk_->board.Insert(FromScreen(std::move(item)))) {
        SetShown(true);
        selected_ = static_cast<int>(*index);
        Changed();
    }
}

void ReferenceDesk::Carry(ReferenceItem item, const QPointF& global) {
    if (!desk_) {
        return;
    }
    item.center = Local(global);
    item = FromScreen(std::move(item));
    if (carrying_) {
        desk_->board.Replace(static_cast<size_t>(selected_), std::move(item));
    } else {
        desk_->undo.Keep(desk_->board);
        SetShown(true);
        carrying_ = true;
        selected_ = static_cast<int>(*desk_->board.Insert(std::move(item)));
    }
    Changed();
}

void ReferenceDesk::DropCarried(bool keep) {
    if (!carrying_) {
        return;
    }
    carrying_ = false;
    if (!keep) {
        desk_->undo.Undo(desk_->board);
        selected_ = -1;
    }
    Changed();
}

void ReferenceDesk::SetShown(bool on) {
    if (shown_ == on) {
        return;
    }
    shown_ = on;
    Layout();
    emit changed();
}

} // namespace Draw
