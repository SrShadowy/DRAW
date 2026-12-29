#pragma once

#include "coop_dialogs.hpp"

#include <QString>
#include <QWidget>
#include <memory>
#include <vector>

namespace Ui {
class CoopRoomPanel;
}

namespace Draw {

// Como está a ligação com a sala, dito para quem desenha.
enum class CoopLink {
    Opening,      // criando no servidor ou entrando
    Good,
    Slow,
    Reconnecting,
    ServerLost,   // anfitrião: o servidor de salas caiu, mas quem entrou continua
};

struct CoopLinkText {
    QString title;
    QString text;
};
[[nodiscard]] CoopLinkText DescribeCoopLink(CoopLink link);

struct CoopRoomView {
    QString room;
    CoopLink link = CoopLink::Opening;
    std::vector<CoopPerson> people;
    int rtt_ms = -1;          // < 0 = ainda não medido
    QString via;              // por onde a sala passa
    QString share_label;      // o botão do convite; vazio = nada a passar ainda
    QString leave_label;
};

// O painel da sala: conexão, quem está nela, convite e sair. Fora de sala, o caminho para uma.
// Formulário em coop_room_panel.ui.
class CoopRoomPanel final : public QWidget {
    Q_OBJECT
public:
    explicit CoopRoomPanel(QWidget* parent = nullptr);
    ~CoopRoomPanel() override;

    void ShowRoom(const CoopRoomView& view);
    void ShowNoRoom();

signals:
    void OpenRequested();
    void ShareRequested();
    void LeaveRequested();
    // Só no anfitrião, pelo botão ao lado do nome.
    void SpectatorRequested(quint16 peer_id, bool spectator);
    void RemoveRequested(quint16 peer_id, bool ban);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void FitLinkText();
    void AddPersonButtons();
    void OpenPersonMenu(const CoopPerson& person, const QPoint& global_pos);
    void ShowDetails(bool open);

    std::unique_ptr<Ui::CoopRoomPanel> ui_;
    std::vector<CoopPerson> people_;
};

} // namespace Draw
