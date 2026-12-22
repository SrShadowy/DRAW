#pragma once

#include <QString>
#include <vector>

namespace Draw::Gpu {

// Uma placa de vídeo da máquina, como o seletor das Preferências a mostra.
struct Device {
    QString id;         // identificador estável, gravado nas preferências ("" nunca: isso é "automática")
    QString name;       // nome para a pessoa ("AMD Radeon RX 9070 XT")
    bool primary = false;   // a que o sistema usa para a tela (no notebook, costuma ser a integrada)
};

// As placas que o DRAW pode usar para a parte de GPU (vista, carimbo, camada residente).
//
// Notebook com placa integrada e dedicada: a escolha automática do sistema cai quase sempre na
// integrada, que é a que acende a tela. O seletor existe para a pessoa mandar o trabalho para a
// dedicada. O contexto do DRAW não tem janela (o resultado volta por leitura), então a placa do
// trabalho não precisa ser a da tela.
//
// Linux: uma entrada por placa em /sys/class/drm, com o nome da base pci.ids do sistema; a escolha
// vira DRI_PRIME=<id> (Mesa) e, com o driver proprietário da NVIDIA, as variáveis de offload dele.
// Windows: o sistema só deixa escolher por perfil ("alto desempenho" ou "economia de energia"), por
// aplicativo, na mesma chave que Configurações → Tela → Elementos gráficos grava.
// Outros sistemas: lista vazia; fica só a escolha automática.
[[nodiscard]] std::vector<Device> ListDevices();

// A mesma listagem do Linux a partir de pastas dadas (a de DRM e a base de nomes), para teste.
[[nodiscard]] std::vector<Device> ListDevicesFromSysfs(const QString& drm_root, const QString& pci_ids_path);

// Aplica a escolha ("" = automática: não mexe em nada). Só tem efeito ANTES de o contexto de OpenGL
// do DRAW existir: o sistema decide a placa quando ele é criado. Devolve false quando a escolha já
// não pode valer nesta sessão (o contexto já existe com outra placa, ou o sistema só troca ao
// reabrir o programa): vale no próximo início.
bool ApplyDevicePreference(const QString& id);

// A escolha que valeu para o contexto desta sessão ("" = automática).
[[nodiscard]] QString AppliedDevicePreference();

} // namespace Draw::Gpu
