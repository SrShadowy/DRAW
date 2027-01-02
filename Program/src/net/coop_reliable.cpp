#include "coop_reliable.hpp"

#include <utility>

namespace Draw::Coop {

bool IsReliableFromGuest(MsgType type) noexcept {
    switch (type) {
        case MsgType::StrokeBegin:
        case MsgType::StrokePoints:
        case MsgType::StrokeEnd:
        case MsgType::CustomTipData:
        case MsgType::LayerOpRequest:
        case MsgType::LayerEditRequest:
        case MsgType::LineworkOpRequest:
        case MsgType::DeltaSubmit:
        case MsgType::MoveSubmit:
        case MsgType::UndoRequest:
        case MsgType::RedoRequest:
            return true;
        default:
            return false;
    }
}

bool IsUrgentFromGuest(MsgType type) noexcept {
    return type == MsgType::Cursor || type == MsgType::Ping || type == MsgType::Pong;
}

bool IsUrgentFromHost(MsgType type) noexcept {
    return IsUrgentFromGuest(type) || type == MsgType::StrokeBegin || type == MsgType::StrokePoints ||
           type == MsgType::StrokeEnd;
}

bool IsReliableFromHost(MsgType type) noexcept {
    switch (type) {
        case MsgType::RoomSettings:
        case MsgType::Commit:
        case MsgType::CommitTile:
        case MsgType::Rejected:
        case MsgType::LayerOp:
        case MsgType::LineworkOp:
        case MsgType::LayerOwners:
        case MsgType::LayerOwner:
        case MsgType::LayerTree:
        case MsgType::TileVersions:
            return true;
        default:
            return false;
    }
}

bool ReliableOutbox::Push(SharedFrame frame) {
    const size_t size = frame ? frame->size() : 0;
    frames_.push_back(std::move(frame));
    bytes_ += size;
    if (frames_.size() <= limits_.max_frames && bytes_ <= limits_.max_bytes) {
        return true;
    }
    // Estourou: os quadros continuam contados como enviados, mas não há mais o que reenviar.
    DropStored();
    return false;
}

void ReliableOutbox::DropStored() noexcept {
    base_ += frames_.size();
    frames_.clear();
    bytes_ = 0;
}

bool ReliableOutbox::Acknowledge(uint64_t count) noexcept {
    if (count < acked_ || count > SentCount()) {
        return false;
    }
    acked_ = count;
    while (!frames_.empty() && base_ < count) {
        bytes_ -= frames_.front() ? frames_.front()->size() : 0;
        frames_.pop_front();
        ++base_;
    }
    return true;
}

bool ReliableOutbox::CanResendAfter(uint64_t count) const noexcept {
    return count >= base_ && count <= SentCount();
}

void ReliableOutbox::Reset() noexcept {
    frames_.clear();
    base_ = 0;
    acked_ = 0;
    bytes_ = 0;
}

} // namespace Draw::Coop
