#pragma once

#include "layout_state_io.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F9b — perfis de layout (workspaces).
//
// `workspaces.bin` guarda SO a lista de perfis e qual esta ativo. O estado real de cada perfil
// continua sendo um LayoutSnapshot, serializado com o MESMO formato do draw_layout.bin
// (LayoutStateIO::Serialize) — nenhum segundo serializador de layout (inviolavel do roadmap).
inline constexpr char kWorkspaceStoreMagic[8] = {'D', 'R', 'A', 'W', 'W', 'S', 'P', '1'};
inline constexpr uint32_t kWorkspaceStoreVersion = 1;

inline constexpr size_t kMaxWorkspaceFileBytes = 16u * 1024u * 1024u;
inline constexpr uint32_t kMaxProfileNameBytes = 64;
inline constexpr uint32_t kMaxProfiles = 32;
// Nome do perfil de fabrica. Sempre existe, nunca vem do arquivo, nunca e renomeavel/excluivel.
inline constexpr char kDefaultProfileName[] = "Default";

// Visibilidade por componente: o saveState() do Qt nao cobre widgets filhos arbitrarios
// (menu, status, QuickBar, QTabBar), entao cada perfil guarda essa mascara a parte.
enum class ComponentVisibility : uint16_t {
    None = 0,
    Menu = 1u << 0,
    QuickBar = 1u << 1,
    StatusBar = 1u << 2,
    TabBar = 1u << 3,
    DockTool = 1u << 4,
    DockScratchpad = 1u << 5,
    DockColor = 1u << 6,
    DockLayer = 1u << 7,
    All = (1u << 8) - 1u,
};

[[nodiscard]] constexpr uint16_t ToMask(ComponentVisibility v) noexcept {
    return static_cast<uint16_t>(v);
}

struct WorkspaceProfile {
    std::string name;
    // `layout` ja carrega o canvas flutuante (F11: canvas_floating + geometria). Nao ha campo
    // duplicado aqui: o perfil simplesmente embute o snapshot inteiro.
    LayoutSnapshot layout;
    uint16_t visible_components = ToMask(ComponentVisibility::All);
};

struct WorkspaceStoreData {
    std::vector<WorkspaceProfile> profiles;  // SEMPRE inclui o Default na posicao 0
    uint32_t active_index = 0;
};

class WorkspaceProfileIO {
public:
    // Grava atômico. O chamador deve ter passado por Normalize (o Store garante isso), entao o
    // Default pode estar na posicao 0 com o layout do usuario; "Restaurar Default" e uma operacao
    // explicita do Store, nao um efeito colateral de gravar.
    static bool Save(const std::string& path, const WorkspaceStoreData& data);
    // Ausente/corrompido -> false. Quem chama cai no Default de fabrica.
    static bool Load(const std::string& path, WorkspaceStoreData& out);

    // Garante o invariante: Default na posicao 0, nomes unicos, active_index valido.
    // O Default sintetizado (ausente) vem de `default_layout`; o Default ja gravado preserva o
    // layout do usuario (so o NOME e imutavel) para que esconder um painel sobreviva ao restart.
    static void Normalize(WorkspaceStoreData& data, const LayoutSnapshot& default_layout);
    // Perfil de fabrica a partir das constantes do builder + snapshot padrao.
    static WorkspaceProfile MakeDefaultProfile(const LayoutSnapshot& default_layout);

    // Nome valido e unico (fora o proprio `index`, quando renomeando).
    // `kNoProfile` = nenhum indice ignorado.
    static constexpr uint32_t kNoProfile = 0xFFFFFFFFu;
    [[nodiscard]] static bool IsNameAvailable(const WorkspaceStoreData& data, const std::string& name,
                                              uint32_t ignore_index = kNoProfile);
    // Renomeia um perfil. Recusa o Default, nome invalido ou duplicado. Nao grava.
    static bool RenameProfile(WorkspaceStoreData& data, uint32_t index, const std::string& new_name);
    // Remove um perfil. Recusa o Default. Se o removido era o ativo, cai para o Default.
    // Devolve true se removeu. Nao grava.
    static bool DeleteProfile(WorkspaceStoreData& data, uint32_t index);
};

} // namespace Draw
