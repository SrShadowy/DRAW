#include "creator_model.hpp"

#include "../interface/interface_file.hpp"
#include <algorithm>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {
constexpr size_t kMaxUndoSteps = 100;

} // namespace

Model::Model(QObject* parent) : QObject(parent), spec_(*FindFactory(QStringLiteral("essencial"))) {}

void Model::Edit(const std::function<void(InterfaceSpec&)>& change) {
    InterfaceSpec next = spec_;
    change(next);
    if (next == spec_) {
        return;
    }
    if (next.IsFactory()) {
        next.based_on = spec_.name;
        if (next.name == spec_.name) {
            next.name = FreeCopyName(spec_.name);
        }
        next.factory_key.clear();
    }
    Commit(std::move(next));
}

void Model::BeginGesture() {
    in_gesture_ = true;
    gesture_saved_ = false;
}

void Model::EndGesture() {
    in_gesture_ = false;
}

void Model::Start(const InterfaceSpec& spec) {
    past_.clear();
    future_.clear();
    spec_ = spec;
    FixSelection();
    emit changed();
}

void Model::Open(const InterfaceSpec& spec) {
    if (!(spec == spec_)) {
        Commit(spec);
    }
}

void Model::Rename(const QString& name) {
    if (!name.trimmed().isEmpty()) {
        Edit([&](InterfaceSpec& s) { s.name = name.trimmed(); });
    }
}

void Model::Commit(InterfaceSpec next) {
    if (!in_gesture_ || !gesture_saved_) {
        past_.push_back(spec_);
        gesture_saved_ = in_gesture_;
        if (past_.size() > kMaxUndoSteps) {
            past_.erase(past_.begin());
        }
    }
    future_.clear();
    spec_ = std::move(next);
    FixSelection();
    emit changed();
}

void Model::Undo() {
    if (past_.empty()) {
        return;
    }
    future_.push_back(std::exchange(spec_, past_.back()));
    past_.pop_back();
    FixSelection();
    emit changed();
}

void Model::Redo() {
    if (future_.empty()) {
        return;
    }
    past_.push_back(std::exchange(spec_, future_.back()));
    future_.pop_back();
    FixSelection();
    emit changed();
}

void Model::FixSelection() {
    const int where = piece_.isEmpty() ? -1 : spec_.IndexOfZoneWith(piece_);
    if (where < 0) {
        piece_.clear();
    } else {
        zone_ = static_cast<ZoneId>(where);
    }
}

void Model::SelectZone(ZoneId zone) {
    zone_ = zone;
    piece_.clear();
    emit selectionChanged();
}

void Model::SelectPiece(const QString& piece) {
    piece_ = piece;
    FixSelection();
    emit selectionChanged();
}

void Model::Place(const QString& piece, ZoneId zone, int at) {
    const QString id = FreshPieceId(spec_, piece);
    piece_ = id;
    zone_ = zone;
    Edit([&](InterfaceSpec& s) { s.Place(id, zone, at); });
    SelectPiece(id);
}

void Model::RemovePiece(const QString& piece) {
    Edit([&](InterfaceSpec& s) { s.Remove(piece); });
    emit selectionChanged();
}

void Model::MoveInZone(const QString& piece, int step) {
    const int zone = spec_.IndexOfZoneWith(piece);
    if (zone < 0) {
        return;
    }
    Edit([&](InterfaceSpec& s) {
        QStringList& pieces = s.zones[static_cast<size_t>(zone)].pieces;
        const int from = static_cast<int>(pieces.indexOf(piece));
        const int to = from + step;
        if (to >= 0 && to < pieces.size()) {
            pieces.move(from, to);
        }
    });
}

ZoneId Model::HomeFor(const QString& piece) const {
    const PieceInfo* info = FindPiece(piece);
    const PieceShape shape = info ? info->shape : PieceShape::Strip;
    if (shape == PieceShape::Tools) {
        return ZoneId::Left1;
    }
    const std::vector<ZoneId> wanted = shape == PieceShape::Panel
        ? std::vector<ZoneId>{ZoneId::Right1, ZoneId::Left2, ZoneId::Right2}
        : std::vector<ZoneId>{ZoneId::Top1, ZoneId::Top2, ZoneId::Top3};
    const auto on = std::find_if(wanted.begin(), wanted.end(), [this](ZoneId id) { return spec_.At(id).on; });
    return on == wanted.end() ? wanted.front() : *on;
}

} // namespace Draw::Creator
