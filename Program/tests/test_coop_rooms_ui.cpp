// F66 — a janela das salas: lista, convite ou IP, criar; e a sala online inteira pela interface, com
// duas janelas do DRAW e o servidor de salas de mentira.
//
// DRAW_TEST_SHOTS=<pasta> grava uma imagem de cada aba.

#undef NDEBUG
#include <cassert>

#include "../src/net/coop_host.hpp"
#include "../src/net/coop_room_server.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/coop/coop_server_dialog.hpp"
#include "../src/ui/main_window/startmain.h"
#include "canvas_pixel_hash.hpp"
#include "coop/fake_room_server.hpp"
#include "event_wait.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWaitMs = 20000;

template <typename Condition>
bool WaitUntil(Condition&& condition) {
    return DrawTest::WaitFor(std::forward<Condition>(condition), kWaitMs);
}

template <typename T>
T& Child(const QWidget& parent, const char* name) {
    T* found = parent.findChild<T*>(QString::fromLatin1(name));
    assert(found);
    return *found;
}

void Shoot(QWidget& widget, const char* name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        widget.grab().save(folder + "/" + name + ".png");
    }
}

void Confirm(const QWidget& dialog) {
    dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
}

void OpenTab(const QWidget& dialog, CoopRoomsDialog::Page page) {
    Child<QTabWidget>(dialog, "tabs").setCurrentIndex(static_cast<int>(page));
}

void TestList(DrawTest::FakeRoomServer& server) {
    std::cout << "[lista] salas na tabela; de outra versão ou cheia não dá para escolher\n";
    server.list_json = R"({"version":1,"rooms":[
        {"id":"KXPT7M2Q","name":"Desenho livre","host":"Sumi","people":3,"capacity":8,"locked":false,"protocol":15},
        {"id":"AAAA2222","name":"Estudo de <b>cor</b>","host":"Leo","people":2,"capacity":4,"locked":true,"protocol":15},
        {"id":"BBBB2222","name":"Rabiscos","host":"Gil","people":1,"capacity":8,"locked":false,"protocol":14},
        {"id":"CCCC2222","name":"Lotada","host":"Bia","people":4,"capacity":4,"locked":false,"protocol":15}]})";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Online, "Ana", QString(), QString());
    dialog.show();
    auto& table = Child<QTableWidget>(dialog, "tableRooms");
    const bool filled = WaitUntil([&]() { return table.rowCount() == 4; });
    assert(filled);
    assert(table.item(1, 0)->text() == "Estudo de <b>cor</b>" && table.item(0, 2)->text() == "3/8");
    Confirm(dialog);
    assert(dialog.isVisible() && Child<QLabel>(dialog, "labelError").isVisible());   // nada escolhido

    table.selectRow(2);
    assert(table.selectedItems().isEmpty());
    table.selectRow(3);
    assert(table.selectedItems().isEmpty());

    table.selectRow(0);
    assert(!Child<QLineEdit>(dialog, "editListPassword").isEnabled());
    table.selectRow(1);
    assert(Child<QLineEdit>(dialog, "editListPassword").isEnabled());
    Shoot(dialog, "online");
    Confirm(dialog);
    assert(dialog.isVisible());   // falta a senha
    Child<QPushButton>(dialog, "buttonRefresh").click();
    DrawTest::WaitFor([]() { return false; }, 100);
    assert(table.selectedItems().front()->row() == 1);   // atualizar não perde a escolha
    Child<QLineEdit>(dialog, "editListPassword").setText("segredo");
    Confirm(dialog);
    assert(!dialog.isVisible() && !dialog.WantsToCreate());
    assert(dialog.JoinRequest().room_id == "AAAA2222" && dialog.JoinRequest().password == "segredo");
}

void TestAddress() {
    std::cout << "[convite ou IP] um campo só reconhece os dois\n";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Address, "Ana", QString(), QString());
    dialog.show();
    auto& address = Child<QLineEdit>(dialog, "editAddress");
    address.setText("isso não é nada");
    Confirm(dialog);
    assert(dialog.isVisible());
    address.setText("kxpt 7m2q");
    Shoot(dialog, "convite");
    Confirm(dialog);
    assert(dialog.JoinRequest().room_id == "KXPT7M2Q" && dialog.JoinRequest().typed_address == "KXPT-7M2Q");
    dialog.show();
    address.setText("192.168.0.7");
    Confirm(dialog);
    assert(dialog.JoinRequest().room_id.isEmpty() && dialog.JoinRequest().host == "192.168.0.7");
    assert(dialog.JoinRequest().port == Coop::kDefaultPort);
}

void TestCreate() {
    std::cout << "[criar] online aceita sem senha; por IP, não\n";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Create, "Ana", QString(), QString());
    dialog.show();
    auto& where = Child<QComboBox>(dialog, "comboWhere");
    assert(Child<QWidget>(dialog, "boxOnline").isVisible() && !Child<QWidget>(dialog, "boxLan").isVisible());
    Shoot(dialog, "criar_online");
    where.setCurrentIndex(1);
    assert(!Child<QWidget>(dialog, "boxOnline").isVisible() && Child<QWidget>(dialog, "boxLan").isVisible());
    Shoot(dialog, "criar_ip");
    Confirm(dialog);
    assert(dialog.isVisible());
    where.setCurrentIndex(0);
    Child<QCheckBox>(dialog, "checkListed").setChecked(false);
    Confirm(dialog);
    const CoopHostRequest request = dialog.HostRequest();
    assert(!dialog.isVisible() && dialog.WantsToCreate() && request.online && !request.listed && request.password.empty());
}

// Responde a janela "Trocar..." que o botão abre por cima da das salas.
void ChangeServer(CoopRoomsDialog& dialog, const QString& typed) {
    QTimer::singleShot(0, &dialog, [typed]() {
        auto* server = qobject_cast<CoopServerDialog*>(QApplication::activeModalWidget());
        assert(server);
        auto* ok = server->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        Child<QLineEdit>(*server, "editServer").setText("isso não é um servidor");
        assert(!ok->isEnabled());
        if (typed.isEmpty()) {
            Child<QPushButton>(*server, "buttonDefault").click();
        } else {
            Child<QLineEdit>(*server, "editServer").setText(typed);
        }
        Shoot(*server, "servidor");
        ok->click();
    });
    Child<QPushButton>(dialog, "buttonServer").click();
}

void TestServer(DrawTest::FakeRoomServer& other) {
    std::cout << "[servidor] trocar mostra as salas do outro; voltar ao padrão também funciona\n";
    other.list_json = R"({"version":1,"rooms":[
        {"id":"DDDD2222","name":"Da comunidade","host":"Nina","people":1,"capacity":8,"locked":false,"protocol":15}]})";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Online, "Ana", QString(), QString());
    QStringList chosen;
    QObject::connect(&dialog, &CoopRoomsDialog::ServerChosen, &dialog, [&](const QString& s) { chosen << s; });
    dialog.show();
    auto& table = Child<QTableWidget>(dialog, "tableRooms");
    const bool four = WaitUntil([&]() { return table.rowCount() == 4; });
    assert(four);
    const QString address = Coop::FormatRoomServer(other.Url());
    ChangeServer(dialog, address);
    assert(table.rowCount() == 0 && Child<QLabel>(dialog, "labelServer").text() == address);
    const bool one = WaitUntil([&]() { return table.rowCount() == 1; });
    assert(one);
    table.selectRow(0);
    Confirm(dialog);
    assert(dialog.JoinRequest().room_id == "DDDD2222" && dialog.JoinRequest().room_server == other.Url());
    dialog.show();
    ChangeServer(dialog, QString());
    const bool back = WaitUntil([&]() { return table.rowCount() == 4; });
    assert(back && chosen == QStringList({address, QString()}));
}

QAction* RoomAction(const StartMain& window, const QString& text) {
    for (QAction* top : window.menuBar()->actions()) {
        for (QAction* act : top->menu() ? top->menu()->actions() : QList<QAction*>()) {
            if (act->text() == text) {
                return act;
            }
        }
    }
    return nullptr;
}

// Abre a janela das salas pelo menu e responde por ela.
void Answer(const StartMain& window, const QString& action, const std::function<void(CoopRoomsDialog&)>& fill) {
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&]() {
        if (auto* dialog = qobject_cast<CoopRoomsDialog*>(QApplication::activeModalWidget())) {
            timer.stop();
            fill(*dialog);
            Confirm(*dialog);
        }
    });
    timer.start(20);
    QAction* act = RoomAction(window, action);
    assert(act);
    act->trigger();
}

// `server`: o que o anfitrião escolhe na janela; vazio = o padrão. O convidado nunca mexe no dele.
void TestWholeRoom(const QString& server) {
    std::cout << "[sala online] criar pelo menu, copiar o convite, entrar com ele e encerrar"
              << (server.isEmpty() ? "\n" : " (em outro servidor)\n");
    const QString expected = server.isEmpty() ? QString("KXPT-7M2Q") : "KXPT-7M2Q@" + server;
    StartMain host_window;
    StartMain guest_window;
    host_window.show();
    guest_window.show();
    assert(host_window.ActiveCanvas());
    Answer(host_window, "&Criar sala...", [&](CoopRoomsDialog& dialog) {
        if (!server.isEmpty()) {
            ChangeServer(dialog, server);
        }
        Child<QLineEdit>(dialog, "editNick").setText("Ana");
        Child<QLineEdit>(dialog, "editCreatePassword").setText("segredo");
    });
    auto* host = host_window.findChild<Coop::CoopHost*>();
    assert(host && host->IsOnline());
    assert(host_window.SettingsStore().Settings().coop_room_server == server.toStdString());
    QDialog* invite = nullptr;
    const bool shown = WaitUntil([&]() { return (invite = host_window.findChild<QDialog*>("CoopInviteDialog")) != nullptr; });
    assert(shown && Child<QLabel>(*invite, "labelInvite").text() == expected);
    Shoot(*invite, "convite_pronto");
    invite->close();

    QApplication::clipboard()->clear();
    QAction* copy = RoomAction(host_window, "Copiar &convite");
    assert(copy && copy->isEnabled());
    copy->trigger();
    assert(QApplication::clipboard()->text() == expected);

    Answer(guest_window, "&Entrar em sala...", [&](CoopRoomsDialog& dialog) {
        OpenTab(dialog, CoopRoomsDialog::Page::Address);
        Child<QLineEdit>(dialog, "editNick").setText("Leo");
        Child<QLineEdit>(dialog, "editAddress").setText(expected);
        Child<QLineEdit>(dialog, "editJoinPassword").setText("segredo");
    });
    const bool together = WaitUntil([&]() { return host->Peers().size() == 2; });
    assert(together);
    for (StartMain* window : {&host_window, &guest_window}) {
        assert(window->GetCanvasWidget()->PerfMonitor().CoopSlowRttMs() == Coop::kSlowOnlineRttWarningMs);
    }
    const auto theirs = guest_window.ActiveCanvas();
    assert(theirs && TestHash::HashCanvasPixels(*theirs) == TestHash::HashCanvasPixels(*host->Document()));

    bool told = false;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, &closer, [&]() {
        if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            told = true;
            box->reject();
        }
    });
    closer.start(20);
    RoomAction(host_window, "&Encerrar sala")->trigger();
    const bool ended = WaitUntil([&]() { return told && RoomAction(guest_window, "&Entrar em sala...")->isEnabled(); });
    assert(ended);
    assert(RoomAction(host_window, "En&dereços da sala..."));   // o menu volta ao de sempre
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* name : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(name, temp_home.path().toUtf8());
    }
    QApplication app(argc, argv);
    DrawTest::FakeRoomServer server;
    assert(server.listening);
    qputenv("DRAW_ROOM_SERVER", server.Url().toString().toUtf8());
    TestList(server);
    DrawTest::FakeRoomServer other;
    assert(other.listening);
    TestServer(other);
    TestAddress();
    TestCreate();
    TestWholeRoom({});
    TestWholeRoom(Coop::FormatRoomServer(other.Url()));
    std::cout << "OK\n";
    return 0;
}
