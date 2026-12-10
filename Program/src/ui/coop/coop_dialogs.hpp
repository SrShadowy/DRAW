#pragma once

#include "../../net/coop_edit_messages.hpp"

#include <QColor>
#include <QDialog>
#include <QString>
#include <cstdint>
#include <memory>
#include <string>

class QComboBox;
class QLineEdit;
class QSpinBox;
class QLabel;
namespace Ui {
class CoopHostDialog;
class CoopJoinDialog;
}

namespace Draw {

// Draw Coop (F14/C1): dialogos de Criar sala / Entrar em sala.

struct CoopHostRequest {
    std::string nick;
    std::string room_name;
    std::string password;
    uint16_t port = 0;
    Coop::RoomMode mode = Coop::RoomMode::PerLayer;
};

struct CoopJoinRequest {
    QString host;
    uint16_t port = 0;
    std::string nick;
    std::string password;
};

class CoopHostDialog final : public QDialog {
    Q_OBJECT
public:
    CoopHostDialog(const QString& default_nick, QWidget* parent = nullptr);
    ~CoopHostDialog() override;
    [[nodiscard]] CoopHostRequest Request() const;

protected:
    void accept() override;

private:
    void RefreshAddresses();

    std::unique_ptr<Ui::CoopHostDialog> ui_;
    QLineEdit* nick_ = nullptr;
    QLineEdit* room_ = nullptr;
    QLineEdit* password_ = nullptr;
    QSpinBox* port_ = nullptr;
    QComboBox* mode_ = nullptr;
    QLabel* addresses_ = nullptr;
    QLabel* error_ = nullptr;
};

class CoopJoinDialog final : public QDialog {
    Q_OBJECT
public:
    CoopJoinDialog(const QString& default_nick, const QString& last_address, QWidget* parent = nullptr);
    ~CoopJoinDialog() override;
    [[nodiscard]] CoopJoinRequest Request() const { return request_; }

protected:
    void accept() override;

private:
    std::unique_ptr<Ui::CoopJoinDialog> ui_;
    QLineEdit* address_ = nullptr;
    QLineEdit* nick_ = nullptr;
    QLineEdit* password_ = nullptr;
    QLabel* error_ = nullptr;
    CoopJoinRequest request_;
};

// Lista legivel dos enderecos desta maquina para passar aos amigos ("IP:porta — rede").
[[nodiscard]] QString DescribeRoomAddresses(uint16_t port);

// Janela com os enderecos e botao de copiar.
void ShowRoomAddressesDialog(QWidget* parent, uint16_t port);

// Cor do participante (RGBA 0xRRGGBBAA do protocolo) como QColor.
[[nodiscard]] QColor CoopPeerQColor(uint32_t rgba);

// Apelido inicial: nome do usuario do sistema, limitado ao tamanho do protocolo.
[[nodiscard]] QString DefaultCoopNick();

} // namespace Draw
