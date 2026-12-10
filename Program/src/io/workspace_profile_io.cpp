#include "workspace_profile_io.hpp"
#include "atomic_file.hpp"
#include "state_crc32.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>
#include <vector>

namespace Draw {

namespace {

// mtime: nenhum. O formato e congelado por versao; campo novo entra no FIM com bump.
struct WorkspaceStoreHeaderV1 {
    char magic[8]{};
    uint32_t version = kWorkspaceStoreVersion;
    uint32_t profile_count = 0;
    uint32_t active_index = 0;
    uint32_t payload_crc32 = 0;
};

// Registro de tamanho fixo seguido dos blobs variaveis (nome e layout).
struct WorkspaceProfileHeaderV1 {
    uint32_t name_len = 0;
    uint32_t layout_len = 0;
    uint16_t visible_components = 0;
    uint16_t reserved = 0;
};

static_assert(std::is_trivially_copyable_v<WorkspaceStoreHeaderV1>);
static_assert(std::is_trivially_copyable_v<WorkspaceProfileHeaderV1>);

[[nodiscard]] bool IsValidName(const std::string& name) noexcept {
    if (name.empty() || name.size() > kMaxProfileNameBytes) {
        return false;
    }
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7F) {
            return false;
        }
    }
    return true;
}

} // namespace

WorkspaceProfile WorkspaceProfileIO::MakeDefaultProfile(const LayoutSnapshot& default_layout) {
    WorkspaceProfile profile;
    profile.name = kDefaultProfileName;
    profile.layout = default_layout;
    profile.visible_components = ToMask(ComponentVisibility::All);
    return profile;
}

void WorkspaceProfileIO::Normalize(WorkspaceStoreData& data, const LayoutSnapshot& default_layout) {
    // 1. O Default sempre existe e sempre esta na posicao 0. Se ja foi gravado, preserva o que o
    // usuario deixou (layout e visibilidade: esconder um painel precisa sobreviver ao restart).
    // So o NOME e imutavel e o layout e revalidado. Ausente/corrompido -> fabrica.
    const std::string default_name = kDefaultProfileName;
    WorkspaceProfile default_profile = MakeDefaultProfile(default_layout);
    for (const auto& profile : data.profiles) {
        if (profile.name == default_name) {
            default_profile.layout = profile.layout;
            default_profile.visible_components = profile.visible_components;
            break;
        }
    }

    std::vector<WorkspaceProfile> normalized;
    normalized.reserve(data.profiles.size() + 1);
    normalized.push_back(std::move(default_profile));

    // 2. Demais perfis: nome valido, unico, sem tocar no Default.
    for (auto& profile : data.profiles) {
        if (profile.name == default_name) {
            continue;
        }
        if (!IsValidName(profile.name)) {
            continue;
        }
        const bool duplicate = std::any_of(
            normalized.begin(), normalized.end(),
            [&profile](const WorkspaceProfile& kept) { return kept.name == profile.name; });
        if (duplicate) {
            continue;
        }
        normalized.push_back(std::move(profile));
        if (normalized.size() >= kMaxProfiles) {
            break;
        }
    }

    // 3. active_index precisa cair dentro da lista (excluir o ativo cai para o Default).
    data.profiles = std::move(normalized);
    if (data.active_index >= data.profiles.size()) {
        data.active_index = 0;
    }
}

bool WorkspaceProfileIO::IsNameAvailable(const WorkspaceStoreData& data, const std::string& name,
                                        uint32_t ignore_index) {
    if (!IsValidName(name)) {
        return false;
    }
    if (name == kDefaultProfileName) {
        return false;   // o Default e reservado: nunca pode ser "ocupado" por outro perfil
    }
    for (uint32_t i = 0; i < data.profiles.size(); ++i) {
        if (i == ignore_index) {
            continue;
        }
        if (data.profiles[i].name == name) {
            return false;
        }
    }
    return true;
}

bool WorkspaceProfileIO::RenameProfile(WorkspaceStoreData& data, uint32_t index,
                                       const std::string& new_name) {
    if (index == 0 || index >= data.profiles.size()) {
        return false;   // o Default (posicao 0) nao e renomeavel
    }
    if (!IsNameAvailable(data, new_name, index)) {
        return false;
    }
    data.profiles[index].name = new_name;
    return true;
}

bool WorkspaceProfileIO::DeleteProfile(WorkspaceStoreData& data, uint32_t index) {
    if (index == 0 || index >= data.profiles.size()) {
        return false;   // o Default (posicao 0) nao e excluivel
    }
    data.profiles.erase(data.profiles.begin() + static_cast<std::ptrdiff_t>(index));
    if (data.profiles.empty()) {
        // Nunca acontece (o Default nunca sai), mas nao deixa a lista vazia por seguranca.
        data.profiles.push_back(MakeDefaultProfile(LayoutSnapshot{}));
    }
    if (data.active_index == index) {
        data.active_index = 0;   // excluir o ativo cai para o Default, sem perder o desenho
    } else if (data.active_index > index) {
        --data.active_index;     // os indices acima do removido andam uma casa
    }
    if (data.active_index >= data.profiles.size()) {
        data.active_index = 0;
    }
    return true;
}

bool WorkspaceProfileIO::Save(const std::string& path, const WorkspaceStoreData& data) {
    if (data.profiles.empty()) {
        return false;
    }

    std::filesystem::path fs_path(path);
    if (fs_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(fs_path.parent_path(), ec);
    }

    std::vector<uint8_t> body;
    body.reserve(256);

    // Ordem do CRC: cabecalho do arquivo, depois o corpo (perfil a perfil). O Load le na MESMA
    // ordem; CRC e sensivel a ordem.
    WorkspaceStoreHeaderV1 hdr{};
    std::memcpy(hdr.magic, kWorkspaceStoreMagic, sizeof(kWorkspaceStoreMagic));
    hdr.version = kWorkspaceStoreVersion;
    hdr.profile_count = static_cast<uint32_t>(data.profiles.size());
    hdr.active_index = data.active_index;
    uint32_t crc = UpdateCrc32(&hdr, offsetof(WorkspaceStoreHeaderV1, payload_crc32));

    for (const auto& profile : data.profiles) {
        std::vector<uint8_t> layout_bytes;
        if (!LayoutStateIO::Serialize(profile.layout, layout_bytes)) {
            return false;
        }
        WorkspaceProfileHeaderV1 ph{};
        ph.name_len = static_cast<uint32_t>(profile.name.size());
        ph.layout_len = static_cast<uint32_t>(layout_bytes.size());
        ph.visible_components = profile.visible_components;

        const size_t offset = body.size();
        body.resize(offset + sizeof(ph));
        std::memcpy(body.data() + offset, &ph, sizeof(ph));
        crc = UpdateCrc32(&ph, sizeof(ph), crc);

        const auto append = [&body, &crc](const void* bytes, size_t len) {
            if (len == 0) {
                return;
            }
            const auto* src = static_cast<const uint8_t*>(bytes);
            body.insert(body.end(), src, src + len);
            crc = UpdateCrc32(bytes, len, crc);
        };
        append(profile.name.data(), profile.name.size());
        append(layout_bytes.data(), layout_bytes.size());
    }

    hdr.payload_crc32 = ~crc;

    AtomicFileWriter writer(path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    if (!body.empty()) {
        writer.Stream().write(reinterpret_cast<const char*>(body.data()),
                              static_cast<std::streamsize>(body.size()));
    }
    return writer.Commit() == Status::Success;
}

bool WorkspaceProfileIO::Load(const std::string& path, WorkspaceStoreData& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (bytes.size() < sizeof(WorkspaceStoreHeaderV1) || bytes.size() > kMaxWorkspaceFileBytes) {
        return false;
    }

    WorkspaceStoreHeaderV1 hdr{};
    std::memcpy(&hdr, bytes.data(), sizeof(hdr));
    if (std::memcmp(hdr.magic, kWorkspaceStoreMagic, sizeof(kWorkspaceStoreMagic)) != 0) {
        return false;
    }
    if (hdr.version != kWorkspaceStoreVersion || hdr.profile_count == 0 ||
        hdr.profile_count > kMaxProfiles) {
        return false;
    }

    size_t cursor = sizeof(hdr);
    uint32_t crc = UpdateCrc32(&hdr, offsetof(WorkspaceStoreHeaderV1, payload_crc32), 0xFFFFFFFFu);

    WorkspaceStoreData data;
    data.active_index = hdr.active_index;
    data.profiles.reserve(hdr.profile_count);

    for (uint32_t i = 0; i < hdr.profile_count; ++i) {
        if (cursor + sizeof(WorkspaceProfileHeaderV1) > bytes.size()) {
            return false;
        }
        WorkspaceProfileHeaderV1 ph{};
        std::memcpy(&ph, bytes.data() + cursor, sizeof(ph));
        cursor += sizeof(ph);
        crc = UpdateCrc32(&ph, sizeof(ph), crc);

        if (ph.name_len == 0 || ph.name_len > kMaxProfileNameBytes ||
            ph.layout_len == 0 || ph.layout_len > bytes.size()) {
            return false;
        }
        if (cursor + ph.name_len + ph.layout_len > bytes.size()) {
            return false;
        }

        WorkspaceProfile profile;
        profile.name.assign(reinterpret_cast<const char*>(bytes.data() + cursor), ph.name_len);
        crc = UpdateCrc32(profile.name.data(), profile.name.size(), crc);
        cursor += ph.name_len;

        if (!LayoutStateIO::Deserialize(bytes.data() + cursor, ph.layout_len, profile.layout)) {
            return false;
        }
        crc = UpdateCrc32(bytes.data() + cursor, ph.layout_len, crc);
        cursor += ph.layout_len;

        profile.visible_components = ph.visible_components;
        // Nada visivel (nem o menu) nao e um layout que o usuario monte: e o retrato do modo
        // imersivo que versoes antigas gravavam ao redimensionar/fechar no TAB. Sem menu nao ha
        // como sair dele pela interface, entao o perfil volta com tudo visivel.
        if (profile.visible_components == ToMask(ComponentVisibility::None)) {
            profile.visible_components = ToMask(ComponentVisibility::All);
        }
        if (!IsValidName(profile.name)) {
            return false;
        }
        data.profiles.push_back(std::move(profile));
    }

    if ((~crc) != hdr.payload_crc32) {
        return false;
    }
    if (data.active_index >= data.profiles.size()) {
        data.active_index = 0;
    }
    out = std::move(data);
    return true;
}

} // namespace Draw
