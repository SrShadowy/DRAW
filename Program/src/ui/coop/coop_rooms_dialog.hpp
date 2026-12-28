#pragma once

#include "../../net/coop_edit_messages.hpp"
#include "../../net/coop_room_directory.hpp"

#include <QDialog>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <cstdint>
#include <memory>
#include <string>

namespace Ui {
class CoopRoomsDialog;
}

namespace Draw {

struct CoopHostRequest {
    std::string room_name;
    std::string password;
    bool online = true;
    bool listed = true;     // só online
    QUrl room_server;       // só online
    uint16_t port = 0;      // só por IP
    int capacity = 0;       // contando quem cria
    Coop::RoomMode mode = Coop::RoomMode::PerLayer;
};

struct CoopJoinRequest {
    QString room_id;        // sala online; vazio = entrar por `host` e `port`
    QUrl room_server;       // onde está a sala online
    QString host;
    uint16_t port = 0;
    std::string password;
    QString typed_address;  // como a pessoa digitou, para lembrar; vazio se escolheu na lista
};

// A janela das salas: a lista das online, a entrada por convite ou IP e a criação. O formulário vive
// em coop_rooms_dialog.ui; aqui entram os valores e as ligações.
class CoopRoomsDialog final : public QDialog {
    Q_OBJECT
public:
    enum class Page { Online, Address, Create };   // na ordem das abas

    // `server`: o servidor de salas guardado; vazio = o padrão.
    CoopRoomsDialog(Page page, const QString& nick, const QString& last_address, const QString& server,
                    QWidget* parent = nullptr);
    ~CoopRoomsDialog() override;

    // O que a pessoa confirmou (a aba aberta ao aceitar).
    [[nodiscard]] bool WantsToCreate() const;
    [[nodiscard]] QString Nick() const;
    [[nodiscard]] CoopHostRequest HostRequest() const;
    [[nodiscard]] const CoopJoinRequest& JoinRequest() const noexcept { return join_; }

signals:
    // A pessoa trocou o servidor. Vale na hora, mesmo que ela não entre em sala nenhuma.
    void ServerChosen(const QString& server);

protected:
    void accept() override;
    void showEvent(QShowEvent* event) override;

private:
    [[nodiscard]] Page CurrentPage() const;
    [[nodiscard]] bool CreatingOnline() const;
    [[nodiscard]] const Coop::OnlineRoom* SelectedRoom() const;
    void OnPageChanged();
    void ChooseServer();
    void ShowServer();
    void RefreshRooms();
    void FillRooms();
    void OnRoomSelected();
    void DescribeTypedAddress();
    void ShowCreateFields();
    // Preenche `join_` ou devolve o que falta corrigir.
    [[nodiscard]] QString TakeJoinFromList();
    [[nodiscard]] QString TakeJoinFromAddress();
    [[nodiscard]] QString CheckCreate() const;
    void ShowError(const QString& text);

    std::unique_ptr<Ui::CoopRoomsDialog> ui_;
    Coop::RoomDirectory directory_;
    QTimer refresh_timer_;
    CoopJoinRequest join_;
};

} // namespace Draw
