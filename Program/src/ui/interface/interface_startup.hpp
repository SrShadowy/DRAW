#pragma once

#include <QString>

class StartMain;

namespace Draw::Zones {

class LiveShell;

// Migração das interfaces por zonas (etapas em F67 no .agentes/ROADMAP_DETALHES.md). Desligada de
// fábrica: sem pedido, a janela abre com os painéis encaixados de sempre e nada daqui é criado.
//
// O pedido vem de Preferências → Interface ou, com prioridade, da variável de ambiente
// DRAW_INTERFACE: "classico", "estudio", "essencial", "imersivo", o caminho de um arquivo .interface
// ou "paineis" (os encaixados, seja qual for a escolha gravada: a saída se uma interface não servir).
// O tema NÃO é tocado: o que a interface diz sobre cor fica guardado nela até a etapa do tema.
inline constexpr char kInterfaceEnvVar[] = "DRAW_INTERFACE";
inline constexpr char kDockPanelsRequest[] = "paineis";

[[nodiscard]] QString RequestedInterface();

// Nulo quando a janela está com os painéis encaixados.
[[nodiscard]] LiveShell* InstalledShell(const StartMain& window);

// O pedido da interface montada agora; vazio com os painéis encaixados.
[[nodiscard]] QString InstalledRequest(const StartMain& window);

// Monta, ou troca se a janela já está por zonas; também com ela aberta. Vazio ou inválido: devolve
// nullptr e a janela fica exatamente como estava.
LiveShell* InstallInterface(StartMain& window, const QString& requested);

// A saída de quem se perdeu numa interface: monta a Clássico de fábrica. Falso, sem fazer nada, com
// os painéis encaixados e na janela de amostra do Criador (ele tem a volta dele).
bool ReturnToClassic(StartMain& window);

} // namespace Draw::Zones
