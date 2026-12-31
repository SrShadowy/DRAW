// F67 — Trocar a ordem das abas puxando, nas caixas de painéis e dentro da Cor, e devolver à Cor.

#include "interface_panels_fixture.hpp"

namespace {

// Os nomes das abas da Cor, na ordem em que aparecem.
QStringList ColorOrder(const Panels& p) {
    QStringList order;
    for (int i = 0; i < p.shell->Bank().ColorTabBar()->count(); ++i) {
        order << p.shell->Bank().PieceOfColorTab(i);
    }
    return order;
}

void TestColorOrder(Panels& p) {
    std::cout << "[2] Abas da Cor: trocar a ordem puxando, e devolver soltando na fileira ou no meio" << std::endl;
    QTabBar* bar = p.shell->Bank().ColorTabBar();
    // Um ponto da aba: 0 é a beirada esquerda, 1 a direita.
    const auto spot = [&](int tab, double share) {
        const QRect rect = bar->tabRect(tab);
        return bar->mapToGlobal(QPoint(rect.left() + static_cast<int>(rect.width() * share), rect.center().y()));
    };
    Drag(*bar, spot(2, 0.5), spot(0, 0.2), [&]() {
        Check(bar->findChild<QWidget*>("tabDropLine") != nullptr, "uma linha mostra onde a aba entra");
        Shot(p.window, "6b_ordem");
    });
    Check(ColorOrder(p) == QStringList({"recentes", "cor", "naveg"}), "Recentes foi para a frente, sem sair da Cor");
    Check(p.Spec().floating.empty() && !bar->findChild<QWidget*>("tabDropLine"), "e nada ficou solto");
    Drag(*bar, spot(1, 0.5), spot(2, 0.9));
    Check(ColorOrder(p) == QStringList({"recentes", "naveg", "cor"}), "a Roda também muda de lugar");
    p.shell->SetSpec(*FromJson(ToJson(p.Spec())));
    QApplication::processEvents();
    Check(ColorOrder(p) == QStringList({"recentes", "naveg", "cor"}), "a ordem vai para o arquivo e volta");

    const QPoint middle = p.shell->mapToGlobal(p.shell->CenterRect().center());
    Drag(*bar, spot(0, 0.5), middle);
    Check(ColorOrder(p).size() == 2 && p.Spec().IndexOfFloatingWith("recentes") >= 0, "puxar para fora ainda solta");
    p.Move("recentes", p.shell->mapFromGlobal(spot(1, 0.9)));
    Check(ColorOrder(p) == QStringList({"naveg", "cor", "recentes"}), "soltar na fileira devolve naquele lugar");
    Check(p.Spec().floating.empty() && !p.Spec().tabbed.contains("recentes"), "e a janelinha some");
    auto* tabs = p.window.findChild<QTabWidget*>("colorTabs");
    Check(p.shell->Bank().PieceOfColorTab(tabs->currentIndex()) == "recentes", "com a aba aberta, para se ver onde caiu");
    Drag(*bar, spot(2, 0.5), middle);
    p.Move("recentes", p.RectOf("cor").center(), [&]() { Shot(p.window, "6c_devolvendo"); });
    Check(ColorOrder(p).contains("recentes") && p.Spec().floating.empty(), "soltar no meio da Cor também devolve");
    Drag(*bar, spot(1, 0.5), spot(0, 0.1));
    Check(p.Spec().color_tabs.isEmpty() && ColorOrder(p) == ColorTabPieces(), "de volta à ordem de sempre");
}

void TestTabOrder() {
    std::cout << "[1] Trocar a ordem das abas de uma caixa puxando o nome, também na janela separada" << std::endl;
    Panels p("classico");
    p.Move("basico", p.RectOf("pinceis").center());
    p.Move("mais", p.RectOf("pinceis").center());
    const auto spot = [&](const QString& id, double share) {
        const QWidget* name = p.Grip(id);
        return name->mapToGlobal(QPoint(static_cast<int>(name->width() * share), name->height() / 2));
    };
    const auto order = [&]() { return p.Box("mais") ? p.Box("mais")->Panels() : QStringList(); };
    const auto pull = [&](const QString& id, const QPoint& to) { Drag(*p.Grip(id), spot(id, 0.5), to); };
    pull("mais", spot("pinceis", 0.2));
    Check(order() == QStringList({"mais", "pinceis", "basico"}), "a última foi para a frente");
    pull("mais", spot("basico", 0.2) + QPoint(0, 14));
    Check(order() == QStringList({"pinceis", "mais", "basico"}), "a primeira foi para o meio, com a mão um pouco abaixo");
    pull("pinceis", spot("basico", 0.9));
    Check(order() == QStringList({"mais", "basico", "pinceis"}), "e para o fim");
    pull("mais", spot("mais", 0.9));
    Check(order() == QStringList({"mais", "basico", "pinceis"}), "soltar nela mesma não muda nada");
    p.Move("rasc", p.shell->mapFromGlobal(spot("basico", 0.2)));
    Check(order() == QStringList({"mais", "rasc", "basico", "pinceis"}), "painel de fora entra entre duas abas");
    p.shell->FloatPanels({"mais", "rasc", "basico", "pinceis"}, QRect(300, 200, 420, 400), true);
    QApplication::processEvents();
    FloatFrame* frame = p.shell->Floats().empty() ? nullptr : p.shell->Floats().front();
    const auto name = [&](const QString& id) {
        QWidget* found = nullptr;
        for (QToolButton* button : frame->findChildren<QToolButton*>("panelName_" + id)) {
            found = button->isVisible() ? button : found;
        }
        return found;
    };
    Check(frame && frame->OwnWindow() && name("pinceis"), "a caixa vai inteira para uma janela separada");
    if (!frame || !name("pinceis")) {
        return;
    }
    QWidget* last = name("pinceis");
    Drag(*last, last->mapToGlobal(last->rect().center()), name("mais")->mapToGlobal(QPoint(3, 8)));
    Check(p.Spec().floating.size() == 1 && p.Spec().floating[0].pieces == QStringList({"pinceis", "mais", "rasc", "basico"}),
          "e lá dentro a ordem também muda");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    qunsetenv(kInterfaceEnvVar);
    QApplication app(argc, argv);
    InstallAppAppearance();
    TestTabOrder();
    {
        Panels p("classico");
        TestColorOrder(p);
    }
    if (g_failures > 0) {
        std::cerr << "InterfaceTabOrderUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "InterfaceTabOrderUi: todos os testes passaram." << std::endl;
    return 0;
}
