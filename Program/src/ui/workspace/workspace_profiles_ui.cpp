#include "workspace_profiles_ui.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../interface/layout_picker.hpp"
#include "../tool_panels/quick_bar_widget.hpp"
#include "window_layout_builder.hpp"
#include "../main_window/startmain.h"
#include <QStringList>

namespace Draw {

void WorkspaceProfilesUi::Install(StartMain& window) {
    if (window.findChild<QObject*>("WorkspaceProfilesHooks")) {
        return;   // idempotente
    }
    auto* hooks = new QObject(&window);
    hooks->setObjectName("WorkspaceProfilesHooks");
    // F9c: soltar/reencaixar o canvas muda o layout do perfil ativo (geometria flutuante).
    QObject::connect(&window, &StartMain::floatingCanvasChanged, hooks, [&window](bool) {
        PersistActiveProfile(window);
    });
}

void WorkspaceProfilesUi::Uninstall(StartMain& window) {
    delete window.findChild<QObject*>("WorkspaceProfilesHooks");
}

void WorkspaceProfilesUi::RestoreActiveProfileVisibility(StartMain& window) {
    const WorkspaceProfile* active = window.ProfileStore().ActiveProfile();
    if (!active) {
        return;
    }
    WindowLayoutBuilder::ApplyVisibility(window, active->visible_components);
}

void WorkspaceProfilesUi::ApplyFloatingAlwaysOnTop(StartMain& window) {
    const bool on_top = window.SettingsStore().Settings().floating_always_on_top;
    for (FloatingCanvasHost* host : window.findChildren<FloatingCanvasHost*>()) {
        if (!host) {
            continue;
        }
        const bool already = (host->windowFlags() & Qt::WindowStaysOnTopHint) != 0;
        if (already == on_top) {
            continue;
        }
        host->setWindowFlag(Qt::WindowStaysOnTopHint, on_top);
        if (host->isVisible()) {
            host->show();   // setWindowFlag esconde a janela; reexibe mantendo a geometria
        }
    }
}

void WorkspaceProfilesUi::PersistActiveProfile(StartMain& window) {
    if (window.IsRestoringLayout()) {
        return;
    }
    const uint32_t index = window.ProfileStore().ActiveIndex();
    if (index >= window.ProfileStore().Profiles().size()) {
        return;
    }
    const LayoutSnapshot snapshot = WindowLayoutBuilder::CaptureSnapshot(window);
    const uint16_t visible = WindowLayoutBuilder::CaptureVisibility(window);
    window.ProfileStore().UpdateProfile(index, snapshot, visible);
}

void WorkspaceProfilesUi::RefreshProfileSelector(StartMain& window) {
    if (Zones::RefreshLayoutPicker(window)) {
        return;
    }
    auto* quick = window.GetQuickBarWidget();
    if (!quick) {
        return;
    }
    QStringList names;
    const auto& profiles = window.ProfileStore().Profiles();
    names.reserve(static_cast<int>(profiles.size()));
    for (const auto& profile : profiles) {
        names << QString::fromStdString(profile.name);
    }
    quick->SetProfileNames(names, static_cast<int>(window.ProfileStore().ActiveIndex()));
}

} // namespace Draw
