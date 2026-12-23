#pragma once

#include "../../io/workspace_profile_io.hpp"
#include <QObject>
#include <QString>
#include <vector>

namespace Draw {

inline constexpr char kWorkspaceStoreFileName[] = "workspaces.bin";

// F9b — perfis de layout ("workspaces"). Guarda a lista de perfis + qual esta ativo em
// `workspaces.bin`. O estado real de cada perfil continua sendo um LayoutSnapshot, com o MESMO
// formato do draw_layout.bin (LayoutStateIO) — nenhum segundo serializador.
//
// Invariantes:
//  - Existe sempre um perfil "Default" na posicao 0, sintetizado a partir das constantes de
//    fabrica quando o arquivo esta ausente/corrompido. Nao e renomeavel nem excluivel.
//  - Excluir o perfil ativo cai para o Default (indice 0); o desenho nunca e tocado.
//  - Gravar `draw_layout.bin` continua sendo responsabilidade do WorkspaceLayoutStore; este
//    arquivo guarda SO a lista de perfis.
class WorkspaceProfileStore : public QObject {
    Q_OBJECT

public:
    explicit WorkspaceProfileStore(QObject* parent = nullptr);
    ~WorkspaceProfileStore() override;   // espera a gravação que estiver a caminho

    // Le `workspaces.bin`; ausente/corrompido -> so o Default de fabrica. Grava o Normalize.
    // `default_layout` e o layout de fabrica usado para sintetizar o Default ausente.
    bool Initialize(const QString& data_dir, const LayoutSnapshot& default_layout);

    [[nodiscard]] const WorkspaceStoreData& Data() const noexcept { return data_; }
    [[nodiscard]] const std::vector<WorkspaceProfile>& Profiles() const noexcept {
        return data_.profiles;
    }
    [[nodiscard]] uint32_t ActiveIndex() const noexcept { return data_.active_index; }
    [[nodiscard]] const WorkspaceProfile* ActiveProfile() const noexcept;
    [[nodiscard]] const WorkspaceProfile* ProfileAt(uint32_t index) const noexcept;

    // Seleciona um perfil ativo. Indice invalido e ignorado. Grava.
    bool SetActive(uint32_t index);
    // Atualiza o conteudo de um perfil (layout + visibilidade) e grava em segundo plano. Recusa
    // indice invalido.
    bool UpdateProfile(uint32_t index, const LayoutSnapshot& layout, uint16_t visible_components);
    // "Salvar layout atual como...": acrescenta um perfil novo, torna-o ativo e grava.
    // Devolve o indice do novo perfil, ou kNoProfile se o nome for invalido/duplicado/limite cheio.
    uint32_t AddProfile(const std::string& name, const LayoutSnapshot& layout,
                        uint16_t visible_components);
    // Renomeia e grava. Recusa o Default/nome invalido/duplicado.
    bool RenameProfile(uint32_t index, const std::string& new_name);
    // Exclui e grava. Recusa o Default. Excluir o ativo cai para o Default.
    bool DeleteProfile(uint32_t index);
    // Reaplica o layout de fabrica no perfil Default e o torna ativo (com `default_layout`).
    bool RestoreDefault(const LayoutSnapshot& default_layout);

    void SaveNow();

signals:
    void profilesChanged();

private:
    void Commit();

    QString path_;
    WorkspaceStoreData data_;
};

} // namespace Draw
