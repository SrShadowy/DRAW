#pragma once

#include <QColor>
#include <QIcon>
#include <QString>
#include <cstdint>
#include <vector>

class QListWidget;

namespace Draw {

// Alguém na sala, como aparece nas listas de pessoas.
struct CoopPerson {
    QString name;
    QString role;   // "você, criou a sala", "reconectando…"; vazio = nada a dizer
    uint32_t color_rgba = 0;
    uint16_t id = 0;
    bool spectator = false;
    bool can_manage = false;   // sou o anfitrião e esta é outra pessoa
    friend bool operator==(const CoopPerson&, const CoopPerson&) = default;
};
// A lista fica com a altura das pessoas (no máximo oito), sem rolagem própria. `min_row_px`: linhas com
// espaço para um botão.
void FillPeopleList(QListWidget& list, const std::vector<CoopPerson>& people, int min_row_px = 0);

// Cor do participante (RGBA 0xRRGGBBAA do protocolo) como QColor, e como quadradinho de lista.
[[nodiscard]] QColor CoopPeerQColor(uint32_t rgba);
[[nodiscard]] QIcon CoopPeerSwatch(uint32_t rgba);

// Corta por BYTES UTF-8 (limite do protocolo), sem partir um caractere ao meio.
[[nodiscard]] QString TruncateUtf8(QString text, size_t max_bytes);

// Apelido inicial: nome do usuario do sistema, limitado ao tamanho do protocolo.
[[nodiscard]] QString DefaultCoopNick();

} // namespace Draw
