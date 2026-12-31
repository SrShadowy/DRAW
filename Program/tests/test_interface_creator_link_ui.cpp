// F67 — a conversa entre o DRAW aberto e o Criador, que roda noutro processo: usar troca a interface na
// hora, salvar atualiza só a que está em uso, e o canal cair não atrapalha ninguém.
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/creator/creator_link.hpp"
#include "../src/ui/creator/creator_program.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"
#include <QApplication>
#include <QLocalSocket>
#include <QStatusBar>
#include <QTemporaryDir>
#include <functional>
#include <iostream>
#include <memory>

using namespace Draw;
using namespace Draw::Creator;
using namespace Draw::Zones;

namespace {

constexpr int kWaitMs = 5000;
int failures = 0;

bool WaitUntil(const std::function<bool()>& condition) {
    return DrawTest::WaitFor(condition, kWaitMs);
}

void Check(bool ok, const QString& what) {
    std::cout << (ok ? "  ok: " : "  FALHOU: ") << what.toStdString() << std::endl;
    failures += ok ? 0 : 1;
}

QString Shown(const StartMain& window) {
    const LiveShell* shell = InstalledShell(window);
    return shell ? shell->Spec().name : QString();
}

void TestUseAndSave(StartMain& window, DrawLink& link) {
    std::cout << "[1] Usar e salvar no Criador" << std::endl;
    link.SayUsed("estudio");
    Check(WaitUntil([&]() { return Shown(window) == FindFactory("estudio")->name; }),
          "com os painéis de sempre, usar já monta a interface");
    InterfaceSpec mine = *FindFactory("essencial");
    mine.factory_key.clear();
    mine.name = "Minha";
    const QString path = PathFor(mine.name);
    Check(SaveInterface(path, mine), "grava a minha");
    link.SayUsed(path);
    Check(WaitUntil([&]() { return Shown(window) == "Minha"; }), "a minha passa a valer com o DRAW aberto");
    mine.At(ZoneId::Right1).size += 40;
    Check(SaveInterface(path, mine), "grava a mudança");
    link.SaySaved(path);
    Check(WaitUntil([&]() { return InstalledShell(window)->Spec().SameLayout(mine); }), "salvar a que está em uso atualiza na hora");
}

void TestWithoutMenu(StartMain& window, DrawLink& link) {
    std::cout << "[2] Salvar sem menu a que está em uso" << std::endl;
    const QString path = InstalledRequest(window);
    const InterfaceSpec before = InstalledShell(window)->Spec();
    InterfaceSpec no_menu = before;
    no_menu.Remove("menu");
    no_menu.Remove("menub");
    Check(SaveInterface(path, no_menu), "grava sem menu");
    link.SaySaved(path);
    Check(WaitUntil([&]() { return window.statusBar()->currentMessage().contains(before.name); }), "o DRAW avisa");
    Check(HasMenu(InstalledShell(window)->Spec()), "e fica com o menu que tinha");
    StartMain reopened;
    Check(!InstallInterface(reopened, path) && !InstalledShell(reopened), "ao reabrir, vêm os painéis de sempre");
}

// O server_ derruba a conexão na destruição do CreatorHost: isso já corrompeu a memória.
void TestCloseWithCreatorOpen() {
    std::cout << "[5] Fechar o DRAW com o Criador aberto" << std::endl;
    auto window = std::make_unique<StartMain>();
    window->show();
    QLocalSocket creator;
    creator.connectToServer(CreatorHost::Of(*window).Listen());
    creator.write("usar\tclassico\n");
    Check(WaitUntil([&]() { return Shown(*window) == FindFactory("classico")->name; }), "o Criador conecta e é ouvido");
    window.reset();
    Check(WaitUntil([&]() { return creator.state() == QLocalSocket::UnconnectedState; }), "o DRAW fecha e o Criador percebe");
}

void TestIgnored(StartMain& window, DrawLink& link) {
    std::cout << "[3] O que não deve mexer no DRAW" << std::endl;
    InterfaceSpec other = *FindFactory("imersivo");
    other.factory_key.clear();
    other.name = "Outra";
    Check(SaveInterface(PathFor(other.name), other), "grava outra");
    link.SaySaved(PathFor(other.name));
    link.SayUsed("/nao/existe.interface");
    link.SayUsed(QString());
    link.SayUsed("essencial");   // a ordem é mantida: quando esta valer, as de cima já foram lidas
    Check(WaitUntil([&]() { return Shown(window) != "Minha"; }) && Shown(window) == FindFactory("essencial")->name,
          "salvar outra, arquivo que sumiu e pedido vazio não mudam nada");
}

void TestAgainAndGone(StartMain& window, const QString& server) {
    std::cout << "[4] Criador já aberto, e canal que cai" << std::endl;
    auto link = std::make_unique<DrawLink>(server);
    int asked = 0;
    QObject::connect(link.get(), &DrawLink::showAsked, &window, [&asked]() { ++asked; });
    link->SayUsed("classico");
    // Pedido antes de a conexão existir se perde: por isso o Criador só fala depois de aberto.
    Check(WaitUntil([&]() {
              link->SayUsed("classico");
              return Shown(window) == FindFactory("classico")->name;
          }), "conecta de novo");
    CreatorHost::Open(window);
    Check(WaitUntil([&]() { return asked == 1; }), "pedir de novo mostra o que já está aberto");
    link.reset();
    QApplication::processEvents();
    Check(Shown(window) == FindFactory("classico")->name, "fechar o Criador não muda o DRAW");
    DrawLink alone{QString()};
    alone.SayUsed("estudio");
    QApplication::processEvents();
    Check(Shown(window) == FindFactory("classico")->name, "sem canal, falar não faz nada");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    InstallAppAppearance();
    SetInterfacesFolder(temp_home.filePath("interface"));
    Check(Asked({"DRAW", "--criador"}) && !Asked({"DRAW", "desenho.draw"}), "o argumento que abre o Criador");
    StartMain window;
    window.resize(1366, 768);
    window.show();
    const QString server = CreatorHost::Of(window).Listen();
    Check(!server.isEmpty(), "o DRAW abre o canal");
    {
        DrawLink link(server);
        Check(WaitUntil([&]() {
                  link.SayUsed("essencial");
                  return Shown(window) == FindFactory("essencial")->name;
              }), "o Criador conecta");
        TestUseAndSave(window, link);
        TestWithoutMenu(window, link);
        TestIgnored(window, link);
    }
    QApplication::processEvents();
    TestAgainAndGone(window, server);
    TestCloseWithCreatorOpen();
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
