#include "theme_preview_session.hpp"
#include "../theme/theme.hpp"
#include "../theme/theme_storage.hpp"
#include <utility>

namespace Draw {

ThemePreviewSession::ThemePreviewSession(std::function<void()> refresh)
    : original_(Theme::Active()), refresh_(std::move(refresh)) {}

ThemePreviewSession::~ThemePreviewSession() {
    Revert();
}

bool ThemePreviewSession::HasChanges() const {
    return !SameTheme(Theme::Active(), original_);
}

void ThemePreviewSession::Preview(const ThemeSpec& spec) {
    if (SameTheme(spec, Theme::Active())) {
        return;
    }
    Theme::SetActive(spec);
    ApplyActive();
}

void ThemePreviewSession::Revert() {
    if (!HasChanges()) {
        return;
    }
    Theme::SetActive(original_);
    ApplyActive();
}

bool ThemePreviewSession::Commit(const QString& path, QString* out_error) {
    if (!HasChanges()) {
        return true;
    }
    if (!ThemeStorage::SaveToFile(path, Theme::Active(), out_error)) {
        return false;
    }
    original_ = Theme::Active();
    return true;
}

void ThemePreviewSession::Keep() {
    original_ = Theme::Active();
}

void ThemePreviewSession::ApplyActive() {
    Theme::ApplyToOpenApplication();
    if (refresh_) {
        refresh_();
    }
}

} // namespace Draw
