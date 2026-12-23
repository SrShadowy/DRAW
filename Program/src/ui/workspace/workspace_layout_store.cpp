#include "workspace_layout_store.hpp"
#include "../../io/background_save.hpp"
#include <QByteArray>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace Draw {

WorkspaceLayoutStore::WorkspaceLayoutStore(QObject* parent)
    : QObject(parent) {
    save_timer_ = new QTimer(this);
    save_timer_->setSingleShot(true);
    save_timer_->setInterval(kLayoutSaveDebounceMs);
    connect(save_timer_, &QTimer::timeout, this, &WorkspaceLayoutStore::PostPendingSave);
}

WorkspaceLayoutStore::~WorkspaceLayoutStore() {
    FlushAll();
    delete save_timer_;
    save_timer_ = nullptr;
    brush_store_.Close();
}

bool WorkspaceLayoutStore::Initialize(const QString& data_dir) {
    QString dir_path = data_dir;
    if (dir_path.isEmpty()) {
        dir_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    QDir dir(dir_path);
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    layout_path_ = dir.filePath("draw_layout.bin");
    brush_path_ = dir.filePath("draw_tools.bin");
    return brush_store_.Open(brush_path_.toStdString(), kDefaultMaxBrushStateBytes);
}

void WorkspaceLayoutStore::SetSnapshotProvider(SnapshotProvider provider) {
    snapshot_provider_ = std::move(provider);
}

void WorkspaceLayoutStore::SetPersistHook(PersistHook hook) {
    persist_hook_ = std::move(hook);
}

void WorkspaceLayoutStore::NotifyPersist() {
    if (persist_hook_) {
        persist_hook_();
    }
}

bool WorkspaceLayoutStore::LoadWithLegacyFallback(LayoutSnapshot& out_snapshot) const {
    BackgroundSave::Shared().Wait();
    if (!layout_path_.isEmpty() && LayoutStateIO::Load(layout_path_.toStdString(), out_snapshot)) {
        return true;
    }

    QSettings settings("DRAW", "DrawStudio");
    const bool has_geo = settings.contains("geometry");
    const bool has_state = settings.contains("windowState");
    if (!has_geo && !has_state) {
        return false;
    }

    out_snapshot = LayoutSnapshot{};
    if (has_geo) {
        QByteArray geo = settings.value("geometry").toByteArray();
        out_snapshot.qt_geometry.assign(
            reinterpret_cast<const uint8_t*>(geo.constData()),
            reinterpret_cast<const uint8_t*>(geo.constData()) + geo.size());
    }
    if (has_state) {
        QByteArray st = settings.value("windowState").toByteArray();
        out_snapshot.qt_window_state.assign(
            reinterpret_cast<const uint8_t*>(st.constData()),
            reinterpret_cast<const uint8_t*>(st.constData()) + st.size());
    }
    return true;
}

void WorkspaceLayoutStore::ScheduleSave() {
    has_pending_save_ = true;
    if (save_timer_) {
        save_timer_->start();
    }
}

void WorkspaceLayoutStore::SaveLayoutNow(const LayoutSnapshot& snapshot) {
    if (layout_path_.isEmpty()) {
        return;
    }
    has_pending_save_ = false;
    if (save_timer_ && save_timer_->isActive()) {
        save_timer_->stop();
    }
    BackgroundSave::Shared().Wait();   // uma gravação atrasada não pode passar por cima desta
    LayoutStateIO::Save(layout_path_.toStdString(), snapshot);
    NotifyPersist();
    BackgroundSave::Shared().Wait();
}

void WorkspaceLayoutStore::FlushPendingSave() {
    PostPendingSave();
    BackgroundSave::Shared().Wait();
}

void WorkspaceLayoutStore::PostPendingSave() {
    if (!has_pending_save_ || !snapshot_provider_ || layout_path_.isEmpty()) {
        return;
    }
    has_pending_save_ = false;
    const std::string path = layout_path_.toStdString();
    BackgroundSave::Shared().Post(path, [path, snapshot = snapshot_provider_()]() {
        LayoutStateIO::Save(path, snapshot);
    });
    NotifyPersist();
}

void WorkspaceLayoutStore::FlushAll() {
    if (save_timer_ && save_timer_->isActive()) {
        save_timer_->stop();
    }
    FlushPendingSave();
    brush_store_.Flush();
}

} // namespace Draw
