// F66 — a janela das salas: lista, convite ou IP, criar; e a sala online inteira pela interface, com
// duas janelas do DRAW e o servidor de salas de mentira.
//
// DRAW_TEST_SHOTS=<pasta> grava uma imagem de cada tela.

#undef NDEBUG
#include <cassert>

#include "../src/net/coop_host.hpp"
#include "../src/net/coop_room_server.hpp"
#include "../src/ui/coop/coop_invite_dialog.hpp"
#include "../src/ui/coop/coop_room_row.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/coop/coop_server_dialog.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "app_font.hpp"
#include "canvas_pixel_hash.hpp"
#include "coop/fake_room_server.hpp"
#include "event_wait.hpp"

#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QLabel>
#include <QDockWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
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
        QApplication::processEvents();   // assenta o leiaute
        widget.grab().save(folder + "/" + name + ".png");
    }
}

void Click(const QWidget& parent, const char* name) {
    Child<QPushButton>(parent, name).click();
}

void TestList(DrawTest::FakeRoomServer& server) {
    std::cout << "[lista] situação por extenso; cheia ou de outra versão não tem botão; a senha abre na linha\n";
    server.list_json = R"({"version":1,"rooms":[
        {"id":"KXPT7M2Q","name":"Desenho livre","host":"Sumi","people":3,"capacity":8,"locked":false,"protocol":16},
        {"id":"AAAA2222","name":"Estudo de <b>cor</b>","host":"Leo","people":2,"capacity":4,"locked":true,"protocol":16},
        {"id":"BBBB2222","name":"Rabiscos","host":"Gil","people":1,"capacity":8,"locked":false,"protocol":14},
        {"id":"CCCC2222","name":"Lotada","host":"Bia","people":4,"capacity":4,"locked":false,"protocol":16}]})";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Home, "Ana", QString(), QString());
    dialog.show();
    const bool filled = WaitUntil([&]() { return dialog.findChildren<CoopRoomRow*>().size() == 4; });
    assert(filled);
    QApplication::processEvents();
    auto& open = Child<CoopRoomRow>(dialog, "room_KXPT7M2Q");
    auto& locked = Child<CoopRoomRow>(dialog, "room_AAAA2222");
    auto& old = Child<CoopRoomRow>(dialog, "room_BBBB2222");
    auto& full = Child<CoopRoomRow>(dialog, "room_CCCC2222");
    assert(open.y() < locked.y() && locked.y() < old.y() && old.y() < full.y());
    assert(Child<QLabel>(open, "labelState").text() == "Livre");
    assert(Child<QLabel>(locked, "labelState").text() == "Com senha");
    assert(Child<QLabel>(old, "labelState").text() == "Usa outra versão do DRAW");
    assert(Child<QLabel>(full, "labelState").text() == "Cheia");
    assert(Child<QLabel>(locked, "labelName").text() == "Estudo de <b>cor</b>");
    assert(!Child<QPushButton>(old, "buttonEnter").isVisible() && !Child<QPushButton>(full, "buttonEnter").isVisible());
    const QSize button = Child<QPushButton>(open, "buttonEnter").size();   // todo "Entrar" tem o mesmo tamanho
    assert(button == Child<QPushButton>(locked, "buttonEnter").size() && button == Child<QPushButton>(dialog, "buttonJoin").size());
    assert(Child<QLabel>(open, "labelState").x() == Child<QLabel>(old, "labelState").x());   // colunas alinhadas
    Shoot(dialog, "inicio");

    Click(locked, "buttonEnter");
    auto& password = Child<QLineEdit>(locked, "editPassword");
    assert(dialog.isVisible() && password.isVisible());
    Click(locked, "buttonPasswordEnter");
    assert(dialog.isVisible());   // falta a senha
    password.setText("segredo");
    server.list_json.replace("\"people\":2", "\"people\":3");
    Click(dialog, "buttonCreate");
    Click(dialog, "buttonBack");
    const bool updated = WaitUntil([&]() { return Child<QLabel>(locked, "labelPeople").text() == "3 de 4"; });
    assert(updated && password.isVisible() && password.text() == "segredo");   // atualizar não perde a senha
    Shoot(dialog, "inicio_senha");
    Click(locked, "buttonPasswordEnter");
    assert(!dialog.isVisible() && !dialog.WantsToCreate());
    assert(dialog.JoinRequest().room_id == "AAAA2222" && dialog.JoinRequest().password == "segredo");
}

void TestAddress() {
    std::cout << "[convite ou endereço] um campo só reconhece os dois e diz o que entendeu\n";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Home, "Ana", QString(), QString());
    dialog.show();
    auto& address = Child<QLineEdit>(dialog, "editAddress");
    auto& note = Child<QLabel>(dialog, "labelAddressKind");
    assert(!Child<QLineEdit>(dialog, "editJoinPassword").isVisible());
    for (const char* wrong : {"", "isso não é nada", "KXPT-7M2"}) {   // o último é um convite pela metade
        address.setText(wrong);
        Click(dialog, "buttonJoin");
        assert(dialog.isVisible() && note.property("role").toString() == "bad");
    }
    address.setText("KXPT-7M2Q@salas.exemplo.com");
    assert(note.text().contains("salas.exemplo.com") && Child<QLineEdit>(dialog, "editJoinPassword").isVisible());
    Shoot(dialog, "convite");
    address.setText("kxpt 7m2q");
    Child<QLineEdit>(dialog, "editNick").setText("  ");
    Click(dialog, "buttonJoin");
    assert(dialog.isVisible() && Child<QLabel>(dialog, "labelHomeError").isVisible());
    Child<QLineEdit>(dialog, "editNick").setText("Ana");
    Click(dialog, "buttonJoin");
    assert(dialog.JoinRequest().room_id == "KXPT7M2Q" && dialog.JoinRequest().typed_address == "KXPT-7M2Q");
    dialog.show();
    address.setText("192.168.0.7");
    Click(dialog, "buttonJoin");
    assert(dialog.JoinRequest().room_id.isEmpty() && dialog.JoinRequest().host == "192.168.0.7");
    assert(dialog.JoinRequest().port == Coop::kDefaultPort);
}

void TestCreate() {
    std::cout << "[criar] quem pode entrar: convite, todo mundo ou a rede (que exige senha)\n";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Create, "Ana", QString(), QString());
    dialog.show();
    assert(dialog.HostRequest().online && !dialog.HostRequest().listed);   // de fábrica, só com convite
    Shoot(dialog, "criar");
    Child<QRadioButton>(dialog, "radioPublic").setChecked(true);
    assert(dialog.HostRequest().online && dialog.HostRequest().listed);
    Click(dialog, "buttonMore");
    assert(Child<QWidget>(dialog, "boxMore").isVisible() && !Child<QWidget>(dialog, "spinPort").isVisible());
    Child<QRadioButton>(dialog, "radioLan").setChecked(true);
    assert(Child<QWidget>(dialog, "spinPort").isVisible() && !dialog.HostRequest().online);
    Click(dialog, "buttonConfirmCreate");
    assert(dialog.isVisible() && Child<QLabel>(dialog, "labelPasswordNote").property("role").toString() == "bad");
    Shoot(dialog, "criar_rede");
    // Clicar em qualquer parte do quadro escolhe a opção.
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(&Child<QFrame>(dialog, "optionInvite"), &press);
    assert(Child<QRadioButton>(dialog, "radioInvite").isChecked());
    Child<QLineEdit>(dialog, "editRoom").setText(" ");
    Click(dialog, "buttonConfirmCreate");
    assert(dialog.isVisible());
    Child<QLineEdit>(dialog, "editRoom").setText("Estudo");
    Click(dialog, "buttonConfirmCreate");
    const CoopHostRequest request = dialog.HostRequest();
    assert(!dialog.isVisible() && dialog.WantsToCreate() && request.online && !request.listed && request.password.empty());
}

void TestInvitation() {
    std::cout << "[convite pronto] servidor comprido não empurra o código; na rede, um endereço por linha\n";
    CoopInvitation online;
    online.room_id = "KXPT7M2Q";
    online.room_server = QUrl("https://salas.clube-de-ilustracao-digital-do-interior.comunidade.exemplo.com.br");
    CoopInviteDialog dialog(online);
    CoopInviteDialog usual(CoopInvitation{"KXPT7M2Q", Coop::RoomServerUrl(), 0, false});
    for (CoopInviteDialog* d : {&dialog, &usual}) {
        d->setAttribute(Qt::WA_DeleteOnClose, false);
        d->ShowPeople({{"Ana", "você, criou a sala", 0xE53935FF}, {"Leo", "", 0x1E88E5FF}});
        d->show();
    }
    QApplication::processEvents();
    assert(Child<QLabel>(dialog, "labelInvite").height() == Child<QLabel>(usual, "labelInvite").height());
    assert(dialog.width() == usual.width());
    Shoot(dialog, "convite_pronto_comprido");
    CoopInviteDialog lan(CoopInvitation{{}, {}, Coop::kDefaultPort, true});
    lan.setAttribute(Qt::WA_DeleteOnClose, false);
    lan.ShowPeople({{"Ana", "você, criou a sala", 0xE53935FF}});
    lan.show();
    assert(Child<QWidget>(lan, "boxLan").isVisible() && !Child<QWidget>(lan, "boxOnline").isVisible());
    Shoot(lan, "convite_pronto_rede");
}

// Responde a janela de servidores que o link abre por cima da das salas: adiciona `typed` e usa; vazio
// = volta ao padrão.
void ChangeServer(CoopRoomsDialog& dialog, const QString& typed, const char* button = "buttonServer") {
    QTimer::singleShot(0, &dialog, [typed]() {
        auto* server = qobject_cast<CoopServerDialog*>(QApplication::activeModalWidget());
        assert(server);
        if (typed.isEmpty()) {
            server->findChildren<QRadioButton*>().front()->setChecked(true);
        } else {
            Click(*server, "buttonAdd");
            Child<QLineEdit>(*server, "editNewAddress").setText(typed);
            Click(*server, "buttonConfirmAdd");
            const auto url = Coop::ParseRoomServer(typed);
            const bool added = WaitUntil([&]() { return server->Servers().Find(*url) != nullptr; });
            assert(added);
        }
        Click(*server, "buttonUse");
    });
    Click(dialog, button);
}

// Quem abre direto em "Criar sala" não passa pela lista: a escolha do servidor também está ali.
void TestCreateServer() {
    std::cout << "[criar] escolher o servidor da sala; na rede local ele some\n";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Create, "Ana", QString(), QString());
    dialog.show();
    const QString address = "servidor-da-comunidade-de-desenho.exemplo.com";
    CoopServerList known;   // já guardado: adicionar de novo só o escolhe, sem ir à rede
    known.Load(CoopServerList::DefaultPath());
    known.Add({}, *Coop::ParseRoomServer(address));
    const bool saved = known.Save();
    assert(saved);
    ChangeServer(dialog, address, "buttonCreateServer");
    auto& button = Child<QPushButton>(dialog, "buttonCreateServer");
    assert(dialog.WantsToCreate() && button.isVisible());
    assert(Coop::FormatRoomServer(dialog.HostRequest().room_server).contains("servidor-da-comunidade"));
    QApplication::processEvents();
    assert(!Child<QScrollArea>(dialog, "scrollCreate").horizontalScrollBar()->isVisible());
    Shoot(dialog, "criar_servidor");
    Child<QRadioButton>(dialog, "radioLan").setChecked(true);
    assert(!button.isVisible());
    Child<QRadioButton>(dialog, "radioInvite").setChecked(true);
    assert(button.isVisible());
    ChangeServer(dialog, QString(), "buttonCreateServer");
    assert(dialog.HostRequest().room_server == Coop::RoomServerUrl());
}

void TestServer(DrawTest::FakeRoomServer& other) {
    std::cout << "[servidor] trocar mostra as salas do outro; voltar ao padrão também funciona\n";
    other.list_json = R"({"version":1,"rooms":[
        {"id":"DDDD2222","name":"Da comunidade","host":"Nina","people":1,"capacity":8,"locked":false,"protocol":16}]})";
    CoopRoomsDialog dialog(CoopRoomsDialog::Page::Home, "Ana", QString(), QString());
    QStringList chosen;
    QObject::connect(&dialog, &CoopRoomsDialog::ServerChosen, &dialog, [&](const QString& s) { chosen << s; });
    dialog.show();
    const auto rows = [&]() {
        const auto all = dialog.findChildren<CoopRoomRow*>();   // a que saiu fica escondida até ser apagada
        return std::count_if(all.begin(), all.end(), [](const CoopRoomRow* row) { return !row->isHidden(); });
    };
    const bool four = WaitUntil([&]() { return rows() == 4; });
    assert(four);
    const QString address = Coop::FormatRoomServer(other.Url());
    ChangeServer(dialog, address);
    assert(Child<QPushButton>(dialog, "buttonServer").text().contains(address));
    const bool one = WaitUntil([&]() { return rows() == 1; });
    assert(one);
    Click(Child<CoopRoomRow>(dialog, "room_DDDD2222"), "buttonEnter");
    assert(dialog.JoinRequest().room_id == "DDDD2222" && dialog.JoinRequest().room_server == other.Url());
    dialog.show();
    ChangeServer(dialog, QString());
    const bool back = WaitUntil([&]() { return rows() == 4; });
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
            Click(*dialog, dialog->WantsToCreate() ? "buttonConfirmCreate" : "buttonJoin");
        }
    });
    timer.start(20);
    QAction* act = RoomAction(window, action);
    assert(act);
    act->trigger();
}

void TestRoomPanels(StartMain& host_window, const StartMain& guest_window, Coop::CoopHost& host,
                    const QString& expected) {
    const auto title = [](const StartMain& window) { return Child<QLabel>(*window.RoomDock(), "labelLink").text(); };
    const bool good = WaitUntil([&]() {
        return title(host_window) == "Conexão boa" && title(guest_window) == "Conexão boa";
    });
    assert(good && host_window.RoomDock()->isVisible() && guest_window.RoomDock()->isVisible());
    const auto& people = Child<QListWidget>(*guest_window.RoomDock(), "listPeople");
    assert(people.count() == 2 && people.item(0)->text().contains("Leo") && people.item(0)->text().contains("você"));
    assert(people.item(1)->text().contains("Ana") && people.item(1)->text().contains("criou a sala"));
    QApplication::clipboard()->clear();
    Click(*guest_window.RoomDock(), "buttonCopy");   // quem entrou também pode chamar mais gente
    assert(QApplication::clipboard()->text() == expected);
    constexpr int kSmallLaptopHeight = 768;
    assert(host_window.minimumSizeHint().height() < kSmallLaptopHeight);   // a sala não estica a janela
    Shoot(host_window, "janela");
    Click(*host_window.RoomDock(), "buttonDetails");
    const bool measured = WaitUntil([&]() {
        return Child<QLabel>(*host_window.RoomDock(), "labelRtt").text().endsWith(" ms");
    });
    assert(measured);
    Shoot(*host_window.RoomDock(), "painel_anfitriao");
    auto& guest_title = Child<QLabel>(*guest_window.RoomDock(), "labelLink");
    auto& host_people = Child<QListWidget>(*host_window.RoomDock(), "listPeople");
    host.DebugDropPeer(1);
    const bool dropped = WaitUntil([&]() {
        return guest_title.text() == "Reconectando…" && host_people.item(1)->text().contains("reconectando");
    });
    assert(dropped && title(host_window) == "Conexão boa");
    Shoot(*guest_window.RoomDock(), "painel_caiu");
    const bool returned = WaitUntil([&]() {
        return guest_title.text() == "Conexão boa" && !host_people.item(1)->text().contains("reconectando");
    });
    assert(returned);
}

// O botão fica por cima da linha e não pode tapar o nome: tem de haver tinta entre o quadradinho e ele.
bool ShowsName(QListWidget& list, int index) {
    QApplication::processEvents();
    QRect name = list.visualItemRect(list.item(index));
    constexpr int kSwatchEndPx = 24;
    name.setLeft(name.left() + kSwatchEndPx);
    name.setRight(Child<QToolButton>(*list.itemWidget(list.item(index)), "buttonPerson").mapTo(&list, QPoint()).x() - 1);
    const QImage row = list.viewport()->grab(name).toImage();
    const QRgb paper = row.pixel(0, 0);
    for (int y = 0; y < row.height(); ++y) {
        for (int x = 0; x < row.width(); ++x) {
            if (row.pixel(x, y) != paper) {
                return true;
            }
        }
    }
    return false;
}

// O menu ao lado do nome de quem entrou, no painel do anfitrião.
void PersonAction(StartMain& host_window, const QString& text) {
    auto& list = Child<QListWidget>(*host_window.RoomDock(), "listPeople");
    assert(list.count() == 2 && !list.itemWidget(list.item(0)) && list.itemWidget(list.item(1)));   // só na outra pessoa
    Child<QToolButton>(*list.itemWidget(list.item(1)), "buttonPerson").click();
    auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
    assert(menu);
    const auto actions = menu->actions();
    const auto it = std::find_if(actions.begin(), actions.end(), [&](const QAction* a) { return a->text() == text; });
    assert(it != actions.end());
    Shoot(*menu, "menu_pessoa");
    menu->setActiveAction(*it);
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(menu, &enter);   // como quem escolhe: o menu fecha e a ação sai
    QApplication::processEvents();
}

// Fecha os avisos que aparecerem e guarda o texto do último; na pergunta de banir, responde Banir.
class BoxCloser {
public:
    BoxCloser() {
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this]() {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) {
                return;
            }
            text = box->text();
            const auto buttons = box->buttons();
            const auto ban = std::find_if(buttons.begin(), buttons.end(), [](const auto* b) { return b->text() == "Banir"; });
            if (ban != buttons.end()) {
                Shoot(*box, "banir");
                (*ban)->click();
            } else {
                box->reject();
            }
        });
        timer_.start(20);
    }
    QString text;

private:
    QTimer timer_;
};

void JoinWithInvite(StartMain& window, const QString& invite) {
    Answer(window, "&Desenhar junto...", [&](CoopRoomsDialog& dialog) {
        Child<QLineEdit>(dialog, "editNick").setText("Leo");
        Child<QLineEdit>(dialog, "editAddress").setText(invite);
        Child<QLineEdit>(dialog, "editJoinPassword").setText("segredo");
    });
}

void TestRemovePerson(StartMain& host_window, StartMain& guest_window, Coop::CoopHost& host, const QString& invite) {
    assert(ShowsName(Child<QListWidget>(*host_window.RoomDock(), "listPeople"), 1));
    const auto spectating = [&]() { return host.Peers().back().role == Coop::PeerRole::Spectator; };
    PersonAction(host_window, "&Só assiste");
    assert(spectating());
    PersonAction(host_window, "&Só assiste");
    assert(!spectating());
    assert(guest_window.RoomDock()->findChildren<QToolButton*>("buttonPerson").isEmpty());

    BoxCloser boxes;
    PersonAction(host_window, "&Expulsar da sala");
    assert(host.Peers().size() == 1);
    const bool told = WaitUntil([&]() { return boxes.text == "O anfitrião tirou você da sala."; });
    assert(told);
    JoinWithInvite(guest_window, invite);   // o convite continua valendo
    const bool back = WaitUntil([&]() { return host.Peers().size() == 2; });
    assert(back);

    PersonAction(host_window, "&Banir da sala...");
    assert(host.Peers().size() == 1);
    const auto refused = [&]() { return boxes.text.contains("bloqueou a entrada"); };
    const bool told_ban = WaitUntil(refused);
    assert(told_ban);
    boxes.text.clear();
    JoinWithInvite(guest_window, invite);
    const bool kept_out = WaitUntil(refused);
    assert(kept_out && host.Peers().size() == 1);
}

// `server`: o que o anfitrião escolhe na janela; vazio = o padrão. O convidado nunca mexe no dele.
void TestWholeRoom(const QString& server) {
    std::cout << "[sala online] criar pelo menu, copiar o convite, entrar com ele e encerrar"
              << (server.isEmpty() ? "\n" : " (em outro servidor)\n");
    const QString expected = server.isEmpty() ? QString("KXPT-7M2Q") : "KXPT-7M2Q@" + server;
    StartMain host_window;
    StartMain guest_window;
    host_window.resize(1600, 985);   // uma tela Full HD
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
    assert(shown && Child<QLabel>(*invite, "labelInvite").text() == "KXPT-7M2Q");   // o código, sem o servidor
    assert(Child<QWidget>(*invite, "boxServer").isVisible() == !server.isEmpty());
    assert(Child<QLabel>(*invite, "labelPasswordNote").isVisible() && Child<QLabel>(*invite, "labelAlone").isVisible());
    Click(*invite, "buttonCopy");
    assert(QApplication::clipboard()->text() == expected);
    Click(*invite, "buttonCopyMessage");
    assert(QApplication::clipboard()->text().endsWith(expected));
    Shoot(*invite, server.isEmpty() ? "convite_pronto" : "convite_pronto_servidor");

    QApplication::clipboard()->clear();
    QAction* copy = RoomAction(host_window, "Copiar &convite");
    assert(copy && copy->isEnabled());
    copy->trigger();
    assert(QApplication::clipboard()->text() == expected);

    Answer(guest_window, "&Desenhar junto...", [&](CoopRoomsDialog& dialog) {
        Child<QLineEdit>(dialog, "editNick").setText("Leo");
        Child<QLineEdit>(dialog, "editAddress").setText(expected);
        Child<QLineEdit>(dialog, "editJoinPassword").setText("segredo");
    });
    const bool together = WaitUntil([&]() { return host->Peers().size() == 2; });
    assert(together);
    assert(!Child<QLabel>(*invite, "labelAlone").isVisible() && Child<QListWidget>(*invite, "listPeople").count() == 2);
    Click(*invite, "buttonStart");
    TestRoomPanels(host_window, guest_window, *host, expected);
    for (StartMain* window : {&host_window, &guest_window}) {
        assert(window->GetCanvasWidget()->PerfMonitor().CoopSlowRttMs() == Coop::kSlowOnlineRttWarningMs);
    }
    const auto theirs = guest_window.ActiveCanvas();
    assert(theirs && TestHash::HashCanvasPixels(*theirs) == TestHash::HashCanvasPixels(*host->Document()));

    if (server.isEmpty()) {   // uma vez basta
        TestRemovePerson(host_window, guest_window, *host, expected);
        RoomAction(host_window, "&Encerrar sala")->trigger();
        return;
    }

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
    const bool ended = WaitUntil([&]() { return told && RoomAction(guest_window, "&Desenhar junto...")->isEnabled(); });
    assert(ended);
    assert(RoomAction(host_window, "En&dereços da sala..."));   // o menu volta ao de sempre
    assert(host_window.RoomDock()->isHidden() && guest_window.RoomDock()->isHidden());
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* name : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(name, temp_home.path().toUtf8());
    }
    QApplication app(argc, argv);
    DrawTest::UseAppFont();   // o nome da sala é cortado pela largura
    if (qEnvironmentVariableIsSet("DRAW_TEST_SHOTS")) {
        QWidget themed;   // as janelas daqui não têm a janela principal por trás, de onde vem o tema
        Theme::Apply(&themed);
        app.setStyleSheet(themed.styleSheet());
    }
    DrawTest::FakeRoomServer server;
    assert(server.listening);
    qputenv("DRAW_ROOM_SERVER", server.Url().toString().toUtf8());
    TestList(server);
    DrawTest::FakeRoomServer other;
    assert(other.listening);
    TestServer(other);
    TestCreateServer();
    TestAddress();
    TestCreate();
    TestInvitation();
    TestWholeRoom({});
    TestWholeRoom(Coop::FormatRoomServer(other.Url()));
    std::cout << "OK\n";
    return 0;
}
