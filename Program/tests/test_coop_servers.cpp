// F66 — os servidores de salas guardados: o arquivo (ler, gravar, estragado, repetido, limite), o
// servidor de quem já tinha um e a janela que escolhe, adiciona, tira, desfaz e importa.
//
// DRAW_TEST_SHOTS=<pasta> grava uma imagem de cada situação da janela.

#undef NDEBUG
#include <cassert>

#include "../src/net/coop_room_server.hpp"
#include "../src/ui/coop/coop_server_dialog.hpp"
#include "../src/ui/coop/coop_server_list.hpp"
#include "../src/ui/theme/theme.hpp"
#include "coop/fake_room_server.hpp"
#include "event_wait.hpp"

#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>

using namespace Draw;
using Probe = Coop::RoomServerProbe;

namespace {

constexpr int kWaitMs = 10000;

QUrl Server(const QString& text) {
    const auto url = Coop::ParseRoomServer(text);
    assert(url);
    return *url;
}

void WriteFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    const bool open = file.open(QIODevice::WriteOnly);
    assert(open);
    file.write(bytes);
}

QByteArray ReadFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray ListOf(int count) {
    QByteArray items;
    for (int i = 0; i < count; ++i) {
        items += (i ? "," : "") + QByteArray("{\"name\":\"S\",\"address\":\"s") + QByteArray::number(i) + ".exemplo.com\"}";
    }
    return "{\"version\":1,\"servers\":[" + items + "]}";
}

void TestFile(const QString& folder) {
    std::cout << "[arquivo] gravar e ler de volta; repetido, inválido e o padrão ficam de fora\n";
    const QString path = folder + "/novo/coop_servers.json";
    CoopServerList list;
    assert(list.Load(path) == CoopServerList::LoadState::Missing);
    assert(list.Add("  Clube de\nilustração ", Server("salas.exemplo.com")) == CoopServerList::AddState::Added);
    assert(list.Add("", Server("203.0.113.5:10000")) == CoopServerList::AddState::Added);
    assert(list.Add("De novo", Server("https://SALAS.exemplo.com/status")) == CoopServerList::AddState::Repeated);
    assert(list.Add("Padrão", Coop::RoomServerUrl()) == CoopServerList::AddState::Repeated);
    const bool saved = list.Save();
    assert(saved);
    CoopServerList again;
    assert(again.Load(path) == CoopServerList::LoadState::Loaded && again.Entries() == list.Entries());
    assert(again.Entries()[0].name == "Clube de ilustração");
    assert(again.Entries()[1].name == "http://203.0.113.5:10000");   // sem nome, vale o endereço
    assert(!ReadFile(path).contains(Coop::FormatRoomServer(Coop::RoomServerUrl()).toUtf8()));

    CoopServerList::ImportCount count;
    const auto parsed = CoopServerList::Parse(
        R"({"version":1,"servers":[{"name":"A","address":"a.exemplo.com"},{"name":"B","address":"a.exemplo.com"},
            {"name":"C","address":"ftp://c.exemplo.com"},{"name":"D"},7]})", &count);
    assert(parsed && parsed->size() == 1 && count.repeated == 1 && count.invalid == 3);
    assert(CoopServerList::CleanName(QString("Bom") + QChar(0x202E) + "x" + QChar(0x200B)) == "Bomx");
    assert(CoopServerList::CleanName(QString(500, 'a')).size() == kMaxCoopServerNameLength);
}

void TestLimits() {
    std::cout << "[limite] 50 servidores e 64 KB\n";
    CoopServerList list;
    auto count = list.Import(ListOf(60));
    assert(count && count->added == 50 && count->no_room == 10 && list.Entries().size() == kMaxCoopServers);
    assert(list.Add("Mais um", Server("outro.exemplo.com")) == CoopServerList::AddState::Full);
    // O servidor em uso aparece mesmo assim, e o arquivo não perde nenhum dos 50.
    assert(list.KeepInUse(Server("meu.exemplo.com")) && list.Entries().size() == kMaxCoopServers + 1);
    const auto stored = CoopServerList::Parse(CoopServerList::Serialize(list.Entries()));
    assert(stored && stored->size() == kMaxCoopServers && stored->back().url == Server("s49.exemplo.com"));
    assert(!CoopServerList::Parse(ListOf(1) + QByteArray(static_cast<int>(kMaxCoopServersFileBytes), ' ')));
}

void TestDamaged(const QString& folder) {
    std::cout << "[estragado] guarda uma cópia e recomeça; versão desconhecida também\n";
    const QString path = folder + "/estragado.json";
    for (const QByteArray& bytes : {QByteArray("{\"version\":1,\"serv"), QByteArray(), QByteArray("[]"),
                                    QByteArray("{\"version\":2,\"servers\":[]}")}) {
        WriteFile(path, bytes);
        CoopServerList list;
        assert(list.Load(path) == CoopServerList::LoadState::Damaged && list.Entries().empty());
        assert(ReadFile(list.BackupPath()) == bytes && ReadFile(path) == bytes);   // só a janela grava por cima
    }
    WriteFile(path, "lixo");
    CoopServerDialog dialog(Server("meu.exemplo.com"), nullptr, path);
    assert(dialog.findChild<QLabel*>("labelMessage")->text().contains("estragado.json"));
    assert(ReadFile(dialog.Servers().BackupPath()) == "lixo");
    CoopServerList after;
    assert(after.Load(path) == CoopServerList::LoadState::Loaded);
    assert(after.Entries().size() == 1 && after.Find(Server("meu.exemplo.com")));   // o que estava em uso não se perde
}

void Shoot(QWidget& widget, const char* name) {
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!shots.isEmpty()) {
        QApplication::processEvents();
        widget.grab().save(shots + "/" + name + ".png");
    }
}

void TestDialog(const QString& folder) {
    std::cout << "[janela] adicionar, repetido, tirar o que está em uso, desfazer e importar\n";
    const QString path = folder + "/janela.json";
    CoopServerDialog dialog(Server("antigo.exemplo.com"), nullptr, path);
    const auto click = [&](const char* name) { dialog.findChild<QPushButton*>(name)->click(); };
    const auto rows = [&]() {
        int visible = 0;
        for (auto* radio : dialog.findChildren<QRadioButton*>()) {
            visible += radio->parentWidget()->isHidden() ? 0 : 1;
        }
        return visible;
    };
    const auto stored = [&]() {
        CoopServerList list;
        assert(list.Load(path) == CoopServerList::LoadState::Loaded);
        return list.Entries();
    };
    auto& address = *dialog.findChild<QLineEdit*>("editNewAddress");
    auto& message = *dialog.findChild<QLabel*>("labelMessage");
    assert(rows() == 2 && stored().size() == 1);   // quem já tinha um servidor o encontra na lista

    click("buttonAdd");
    address.setText("qualquercoisa");
    click("buttonConfirmAdd");
    assert(rows() == 2 && dialog.findChild<QLabel*>("labelAddNote")->property("role").toString() == "bad");
    address.setText("KXPT-7M2Q@clube.exemplo.com");   // um convite serve: vale o servidor dele
    dialog.findChild<QLineEdit*>("editNewName")->setText("Clube & amigos");
    click("buttonConfirmAdd");
    assert(rows() == 3 && stored().size() == 2 && stored()[1].name == "Clube & amigos");
    click("buttonAdd");
    address.setText("https://clube.exemplo.com/");
    click("buttonConfirmAdd");
    assert(rows() == 3 && message.text().contains("já estava"));
    click("buttonAdd");
    address.setText("KXPT-7M2Q");   // convite do servidor padrão
    click("buttonConfirmAdd");
    assert(rows() == 3 && message.text().contains("já estava"));

    const auto trash = [&](const QString& name) {
        for (auto* button : dialog.findChildren<QToolButton*>("buttonRemove")) {
            if (button->accessibleName().contains(name) && !button->parentWidget()->isHidden()) {
                return button;
            }
        }
        return static_cast<QToolButton*>(nullptr);
    };
    assert(trash("DRAW")->isHidden());   // o do DRAW não sai
    trash("antigo.exemplo.com")->click();
    assert(rows() == 2 && dialog.InUse() == Coop::RoomServerUrl() && stored().size() == 1);
    click("buttonUndo");
    assert(rows() == 3 && dialog.InUse() == Server("antigo.exemplo.com") && stored().size() == 2);

    const QString incoming = folder + "/lista.json";
    WriteFile(incoming, R"({"version":1,"servers":[{"name":"Maré","address":"mare.exemplo.com"},
        {"name":"Repetido","address":"clube.exemplo.com"}]})");
    dialog.ImportFile(incoming);
    assert(rows() == 4 && dialog.InUse() == Server("antigo.exemplo.com"));   // importar não troca o servidor
    dialog.ImportFile(incoming);
    assert(rows() == 4 && message.text().contains("já tem"));
    WriteFile(incoming, "não é uma lista");
    dialog.ImportFile(incoming);
    assert(rows() == 4);
    dialog.reject();
    assert(dialog.InUse() == Server("antigo.exemplo.com"));   // escolher sem confirmar não vale
}

void TestProbe(const QString& folder) {
    std::cout << "[situação] rápido, acordando, não responde; e só com a janela aberta\n";
    assert(Probe::Classify(150) == Probe::State::Fast && Probe::Classify(250) == Probe::State::Good);
    assert(Probe::Classify(400) == Probe::State::Slow);
    DrawTest::FakeRoomServer awake;
    DrawTest::FakeRoomServer sleeping;
    sleeping.silent = true;
    Coop::ProbeTimeouts timeouts;
    timeouts.waking_ms = 50;
    timeouts.give_up_ms = 400;
    Probe probe(nullptr, timeouts);
    bool woke = false;
    QObject::connect(&probe, &Probe::Changed, &probe, [&](const QUrl& url) {
        woke = woke || (url == sleeping.Url() && probe.StateOf(url) == Probe::State::Waking);
    });
    const QUrl nobody("http://127.0.0.1:1");
    for (const QUrl& url : {awake.Url(), sleeping.Url(), nobody}) {
        probe.Measure(url);
        assert(probe.StateOf(url) == Probe::State::Testing);
    }
    const bool settled = DrawTest::WaitFor([&]() {
        return probe.StateOf(awake.Url()) == Probe::State::Fast && probe.StateOf(sleeping.Url()) == Probe::State::Silent &&
               probe.StateOf(nobody) == Probe::State::Silent;
    }, kWaitMs);
    assert(settled && woke && awake.health_checks == 2);

    const QString path = folder + "/situacao.json";
    CoopServerList list;
    list.Load(path);
    list.Add("Clube de ilustração", awake.Url());
    // Com o prazo de verdade (75 s), "não responde" vem de uma resposta de erro: no Wine o Qt nunca
    // fica sabendo que a porta fechada recusou a conexão.
    DrawTest::FakeRoomServer broken;
    broken.broken = true;
    list.Add("Servidor da Bia", broken.Url());
    const bool saved = list.Save();
    assert(saved);
    CoopServerDialog dialog(awake.Url(), nullptr, path);
    dialog.resize(580, 500);
    DrawTest::WaitFor([]() { return false; }, 100);
    assert(awake.health_checks == 2);   // montada, mas fechada
    dialog.show();
    const auto shows = [&](const char* text) {
        for (auto* label : dialog.findChildren<QLabel*>("labelState")) {
            if (label->text() == text) {
                return true;
            }
        }
        return false;
    };
    const bool shown = DrawTest::WaitFor([&]() { return shows("Rápido") && shows("Não responde agora"); }, kWaitMs);
    assert(shown);
    Shoot(dialog, "servidores");
    dialog.findChild<QPushButton*>("buttonAdd")->click();
    dialog.findChild<QLineEdit*>("editNewAddress")->setText("KXPT-7M2Q@salas.exemplo.com");
    Shoot(dialog, "servidores_adicionar");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir home;
    for (const char* name : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(name, home.path().toUtf8());
    }
    QApplication app(argc, argv);
    if (qEnvironmentVariableIsSet("DRAW_TEST_SHOTS")) {
        QWidget themed;   // as janelas daqui não têm a janela principal por trás, de onde vem o tema
        Theme::Apply(&themed);
        app.setStyleSheet(themed.styleSheet());
    }
    DrawTest::FakeRoomServer standard;   // o padrão dos testes é daqui: nada sai para a internet
    qputenv("DRAW_ROOM_SERVER", standard.Url().toString().toUtf8());
    TestFile(home.path());
    TestLimits();
    TestDamaged(home.path());
    TestDialog(home.path());
    TestProbe(home.path());
    std::cout << "OK\n";
    return 0;
}
