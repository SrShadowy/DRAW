#include "workspace_profile_store.hpp"
#include "../../io/background_save.hpp"
#include <QDir>
#include <QStandardPaths>

namespace Draw {

WorkspaceProfileStore::WorkspaceProfileStore(QObject* parent)
    : QObject(parent) {}

WorkspaceProfileStore::~WorkspaceProfileStore() { BackgroundSave::Shared().Wait(); }

bool WorkspaceProfileStore::Initialize(const QString& data_dir, const LayoutSnapshot& default_layout) {
    QString dir_path = data_dir;
    if (dir_path.isEmpty()) {
        dir_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    QDir dir(dir_path);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    path_ = dir.filePath(kWorkspaceStoreFileName);

    BackgroundSave::Shared().Wait();
    WorkspaceStoreData loaded;
    const bool from_disk = WorkspaceProfileIO::Load(path_.toStdString(), loaded);
    data_ = from_disk ? std::move(loaded) : WorkspaceStoreData{};
    WorkspaceProfileIO::Normalize(data_, default_layout);
    // Grava de volta: o Normalize pode ter criado o Default de fabrica. Sem isso, "Restaurar
    // Default" funcionaria, mas a lista de perfis so seria persistida na proxima mudanca.
    if (!from_disk) {
        SaveNow();
    }
    return from_disk;
}

const WorkspaceProfile* WorkspaceProfileStore::ActiveProfile() const noexcept {
    return ProfileAt(data_.active_index);
}

const WorkspaceProfile* WorkspaceProfileStore::ProfileAt(uint32_t index) const noexcept {
    if (index >= data_.profiles.size()) {
        return nullptr;
    }
    return &data_.profiles[index];
}

bool WorkspaceProfileStore::SetActive(uint32_t index) {
    if (index >= data_.profiles.size() || index == data_.active_index) {
        return false;
    }
    data_.active_index = index;
    Commit();
    return true;
}

bool WorkspaceProfileStore::UpdateProfile(uint32_t index, const LayoutSnapshot& layout,
                                          uint16_t visible_components) {
    if (index >= data_.profiles.size()) {
        return false;
    }
    WorkspaceProfile& profile = data_.profiles[index];
    profile.layout = layout;
    profile.visible_components = visible_components;
    // Acompanha o layout, que é gravado durante o uso (trocar de cor, mexer num painel): em segundo plano.
    if (!path_.isEmpty()) {
        const std::string path = path_.toStdString();
        BackgroundSave::Shared().Post(path, [path, data = data_]() { WorkspaceProfileIO::Save(path, data); });
    }
    emit profilesChanged();
    return true;
}

uint32_t WorkspaceProfileStore::AddProfile(const std::string& name, const LayoutSnapshot& layout,
                                           uint16_t visible_components) {
    if (data_.profiles.size() >= kMaxProfiles ||
        !WorkspaceProfileIO::IsNameAvailable(data_, name)) {
        return WorkspaceProfileIO::kNoProfile;
    }
    WorkspaceProfile profile;
    profile.name = name;
    profile.layout = layout;
    profile.visible_components = visible_components;
    data_.profiles.push_back(std::move(profile));
    data_.active_index = static_cast<uint32_t>(data_.profiles.size() - 1);
    Commit();
    return data_.active_index;
}

bool WorkspaceProfileStore::RenameProfile(uint32_t index, const std::string& new_name) {
    if (!WorkspaceProfileIO::RenameProfile(data_, index, new_name)) {
        return false;
    }
    Commit();
    return true;
}

bool WorkspaceProfileStore::DeleteProfile(uint32_t index) {
    if (!WorkspaceProfileIO::DeleteProfile(data_, index)) {
        return false;
    }
    Commit();
    return true;
}

bool WorkspaceProfileStore::RestoreDefault(const LayoutSnapshot& default_layout) {
    if (data_.profiles.empty()) {
        data_.profiles.push_back(WorkspaceProfileIO::MakeDefaultProfile(default_layout));
    } else {
        data_.profiles[0].layout = default_layout;
        data_.profiles[0].visible_components = ToMask(ComponentVisibility::All);
    }
    data_.active_index = 0;
    Commit();
    return true;
}

void WorkspaceProfileStore::Commit() {
    SaveNow();
    emit profilesChanged();
}

void WorkspaceProfileStore::SaveNow() {
    if (path_.isEmpty()) {
        return;
    }
    BackgroundSave::Shared().Wait();   // uma gravação atrasada não pode passar por cima desta
    WorkspaceProfileIO::Save(path_.toStdString(), data_);
}

} // namespace Draw
