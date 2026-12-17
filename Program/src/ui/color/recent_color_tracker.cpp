#include "recent_color_tracker.hpp"
#include "../workspace/user_settings_store.hpp"
#include <algorithm>

namespace Draw {

RecentColorTracker::RecentColorTracker(UserSettingsStore& store, QObject* parent) : QObject(parent), store_(store) {
    pause_.setSingleShot(true);
    pause_.setInterval(kRecentColorPauseMs);
    connect(&pause_, &QTimer::timeout, this, [this]() { Record(pending_); });
}

bool RecentColorTracker::Listed(Color32 color) const {
    const auto& recent = store_.Settings().palette.recent_colors;
    return std::find(recent.begin(), recent.end(), color) != recent.end();
}

void RecentColorTracker::Adjust(Color32 color) {
    if (color.a == 0) {
        pause_.stop();   // transparente não é cor para anotar
        return;
    }
    pending_ = color;
    pause_.start();
}

void RecentColorTracker::Record(Color32 color) {
    const bool replaces = trial_ && trial_age_.elapsed() < kRecentColorKeptMs;
    if (trial_ == color) {
        return;
    }
    if (Listed(color)) {
        if (replaces) {
            store_.RemoveRecentColor(*trial_);
        }
        trial_.reset();
        return;
    }
    if (replaces) {
        store_.ReplaceRecentColor(*trial_, color);
    } else {
        store_.AddRecentColor(color);
    }
    trial_ = color;
    trial_age_.start();
}

void RecentColorTracker::Pick(Color32 color) {
    pause_.stop();
    trial_.reset();
    store_.AddRecentColor(color);
}

void RecentColorTracker::Used(Color32 color) {
    if (pause_.isActive()) {   // pintou antes da pausa
        pause_.stop();
        Record(pending_);
    }
    trial_.reset();
    if (color.a != 0 && !Listed(color)) {
        store_.AddRecentColor(color);
    }
}

} // namespace Draw
