#pragma once

#include "coop_dialogs.hpp"

#include <QDialog>
#include <QString>
#include <QUrl>
#include <memory>
#include <vector>

class QPushButton;

namespace Ui {
class CoopInviteDialog;
}

namespace Draw {

// O que quem criou a sala precisa mandar para os amigos.
struct CoopInvitation {
    QString room_id;         // sala online; vazio = na rede local, pela `port`
    QUrl room_server;
    uint16_t port = 0;
    bool has_password = false;
};

// "Sua sala está no ar": o convite (ou os endereços, na rede local) e quem já entrou. Não trava a
// janela do DRAW: quem criou pode já estar pintando. Formulário em coop_invite_dialog.ui.
class CoopInviteDialog final : public QDialog {
    Q_OBJECT
public:
    CoopInviteDialog(const CoopInvitation& invitation, QWidget* parent = nullptr);
    ~CoopInviteDialog() override;

    void ShowPeople(const std::vector<CoopPerson>& people);

signals:
    void CloseRoomRequested();

private:
    void ShowOnline(const CoopInvitation& invitation);
    void ShowAddresses(uint16_t port);

    std::unique_ptr<Ui::CoopInviteDialog> ui_;
};

// Copia o texto e mostra `done` no botão por um instante.
void CopyWithFeedback(QPushButton& button, const QString& text, const QString& done);

} // namespace Draw
