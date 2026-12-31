#pragma once

#include <QString>

class StartMain;

namespace Draw::Zones {

class LiveShell;

// Migração das interfaces por zonas (etapas em F67 no .agentes/ROADMAP_DETALHES.md). Desligada de fábrica: sem pedido, a
// janela abre com os painéis encaixados de sempre e nada daqui é criado.
//
// O pedido vem da variável de ambiente DRAW_INTERFACE: "classico", "estudio", "essencial",
// "imersivo" ou o caminho de um arquivo .interface. O tema NÃO é tocado: o que a interface diz sobre
// cor fica guardado nela, sem efeito, até a etapa do tema.
inline constexpr char kInterfaceEnvVar[] = "DRAW_INTERFACE";

[[nodiscard]] QString RequestedInterface();

// Vazio ou inválido: devolve nullptr e a janela fica exatamente como estava.
LiveShell* InstallInterface(StartMain& window, const QString& requested);

} // namespace Draw::Zones
