#pragma once

#include "../../net/coop_room_directory.hpp"

#include <QWidget>
#include <memory>

namespace Ui {
class CoopRoomRow;
}

namespace Draw {

// Uma sala da lista: nome, pessoas, situação e "Entrar". Sala com senha abre o campo dela embaixo.
// Formulário em coop_room_row.ui.
class CoopRoomRow final : public QWidget {
    Q_OBJECT
public:
    explicit CoopRoomRow(QWidget* parent = nullptr);
    ~CoopRoomRow() override;

    // Atualizar a mesma sala não perde a senha que estava sendo digitada.
    void Show(const Coop::OnlineRoom& room);
    void ClosePassword();

signals:
    void PasswordOpened();
    void EnterRequested(const QString& password);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void OnEnter();
    void OnPasswordGiven();
    void OpenPassword(bool open);
    void ElideNames();

    std::unique_ptr<Ui::CoopRoomRow> ui_;
    Coop::OnlineRoom room_;
};

} // namespace Draw
