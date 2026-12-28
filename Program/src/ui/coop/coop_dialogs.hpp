#pragma once

#include <QColor>
#include <QString>
#include <cstdint>

class QWidget;

namespace Draw {

// Lista legivel dos enderecos desta maquina para passar aos amigos ("IP:porta — rede").
[[nodiscard]] QString DescribeRoomAddresses(uint16_t port);

// Sala por IP: os endereços desta máquina, com botão de copiar.
void ShowRoomAddressesDialog(QWidget* parent, uint16_t port);
// Sala online: o convite, com botão de copiar. Não trava a janela: quem criou pode já estar pintando.
void ShowRoomInviteDialog(QWidget* parent, const QString& invite);

// Cor do participante (RGBA 0xRRGGBBAA do protocolo) como QColor.
[[nodiscard]] QColor CoopPeerQColor(uint32_t rgba);

// Corta por BYTES UTF-8 (limite do protocolo), sem partir um caractere ao meio.
[[nodiscard]] QString TruncateUtf8(QString text, size_t max_bytes);

// Apelido inicial: nome do usuario do sistema, limitado ao tamanho do protocolo.
[[nodiscard]] QString DefaultCoopNick();

// Lembra de liberar o DRAW no Firewall do Windows.
[[nodiscard]] QString RoomFirewallNote();

} // namespace Draw
