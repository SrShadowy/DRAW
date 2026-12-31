// F67 — Os pincéis favoritos na coluna das ferramentas das interfaces por zonas, e a ponta do pincel nos
// tamanhos prontos.

#include "../src/brush/brush_manager.hpp"
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/brush/brush_preset_drag.hpp"
#include "../src/ui/interface/favorite_tools.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/tool_panels/brush_size_strip.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"
#include "interface_panels_fixture.hpp"
#include <QDropEvent>
#include <QMenu>
#include <QShortcut>

namespace {

constexpr int kPictureMs = 900;   // só nas imagens: a gaveta termina de deslizar

struct Column {
    Panels p;
    ToolPanelWidget& panel;
    ToolStripWidget& strip;

    explicit Column(const QString& interface)
        : p(interface), panel(*p.window.GetToolPanelWidget()), strip(*panel.GetToolStrip()) {}

    [[nodiscard]] FavoriteTools* Favorites() const { return p.shell->findChild<FavoriteTools*>(); }
    [[nodiscard]] QStringList Shown() const {
        QStringList ids;
        for (const QToolButton* button : Favorites()->Buttons()) {
            if (button->isVisible()) {
                ids << button->property("brush").toString();
            }
        }
        return ids;
    }
};

// Pincéis de verdade, da biblioteca que vem com o programa.
QStringList SomeBrushes(int count) {
    QStringList ids;
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        if (ids.size() < count) {
            ids << BrushPresetKey(preset);
        }
    }
    return ids;
}

void Settle() {
    DrawTest::PumpEventsFor(20);
}

bool Drop(QWidget& grid, const QString& id, const QPoint& pos) {
    const std::unique_ptr<QMimeData> mime(MakeBrushPresetIdMime(id));
    QDragEnterEvent enter(pos, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&grid, &enter);   // sem ele o Qt não entrega o soltar
    QDropEvent drop(pos, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&grid, &drop);
    Settle();
    return drop.isAccepted();
}

void TestMarking(Column& c, const QStringList& ids) {
    std::cout << "[1] Marcar pelo menu da paleta põe o pincel embaixo das ferramentas" << std::endl;
    Check(c.Shown().isEmpty(), "sem favoritos, nada embaixo");
    for (const QString& id : ids) {
        emit c.panel.BrushPalette().favoriteToggled(id, true);
    }
    Settle();
    Check(c.Shown() == ids, "os três aparecem, na ordem");
    const FavoriteTools& favorites = *c.Favorites();
    Check(favorites.height() > 0 && favorites.geometry().bottom() < favorites.parentWidget()->height(),
          "e a coluna abre espaço para eles");
    const auto drawn = [&]() {
        const auto buttons = c.Favorites()->Buttons();
        return std::none_of(buttons.begin(), buttons.end(), [](const QToolButton* b) { return b->icon().isNull(); });
    };
    Check(DrawTest::WaitFor(drawn, kWaitMs), "cada um com o seu traço");
}

void TestUsing(Column& c, const QStringList& ids) {
    std::cout << "[2] Clicar usa; a tecla do pincel também" << std::endl;
    for (const int i : {1, 0}) {
        c.Favorites()->Buttons()[static_cast<size_t>(i)]->click();
        Settle();
        Check(QString::fromStdString(c.panel.ActivePresetId()) == ids[i], "o clique escolhe o pincel");
        Check(c.Favorites()->Buttons()[static_cast<size_t>(i)]->isChecked(), "e ele fica aceso");
        Check(!c.Favorites()->Buttons()[static_cast<size_t>(1 - i)]->isChecked(), "e o outro, apagado");
    }
    BrushPreset preset = *BrushManager::Instance().GetPreset(0);
    preset.toolbar_shortcut = "Ctrl+Alt+F9";
    BrushManager::Instance().UpdatePreset(0, preset);
    c.strip.RefreshFavorites();
    const auto shortcuts = c.p.window.findChildren<QShortcut*>(Qt::FindDirectChildrenOnly);
    const auto key = std::find_if(shortcuts.begin(), shortcuts.end(), [](const QShortcut* s) {
        return s->key() == QKeySequence(QStringLiteral("Ctrl+Alt+F9"));
    });
    Check(key != shortcuts.end(), "a tecla é da janela, que está à vista (a barra antiga, não)");
    c.Favorites()->Buttons()[1]->click();
    if (key != shortcuts.end()) {
        emit (*key)->activated();
        Check(QString::fromStdString(c.panel.ActivePresetId()) == ids[0], "e escolhe o pincel");
    }
}

void TestOrder(Column& c, const QStringList& ids) {
    std::cout << "[3] Soltar um pincel entre os favoritos: entra ali ou muda de lugar" << std::endl;
    QWidget& grid = *c.Favorites()->parentWidget();
    const auto above = [&](int i) {
        const QRect cell = c.Favorites()->Buttons()[static_cast<size_t>(i)]->geometry();
        return c.Favorites()->mapTo(&grid, QPoint(cell.center().x(), cell.top() + 2));
    };
    Check(Drop(grid, ids[2], above(0)) && c.Shown() == QStringList({ids[2], ids[0], ids[1]}), "o último foi para cima");
    Check(Drop(grid, ids[2], above(0)) && c.Shown().size() == 3, "soltar no próprio lugar não tira da lista");
    Check(Drop(grid, ids[2], QPoint(10, grid.height() - 2)) && c.Shown() == ids, "e de volta para o fim");
}

void TestRemoving(Column& c, const QStringList& ids) {
    std::cout << "[4] Tirar pelo menu, e guardado para a próxima vez" << std::endl;
    const std::unique_ptr<QMenu> menu(c.strip.CreateFavoriteMenu(ids[1]));
    menu->actions().last()->trigger();
    Settle();
    Check(c.Shown() == QStringList({ids[0], ids[2]}), "só ele sai");
    c.p.shell->SetSpec(*FindFactory("estudio"));
    Settle();
    Check(!c.Favorites()->InUse() && c.Shown().isEmpty(), "no Estúdio eles já estão em cima: não repete");
    c.p.shell->SetSpec(*FindFactory("essencial"));
    Settle();
    Check(c.Shown().size() == 2, "voltando, aparecem de novo");
}

void TestTips(Column& c) {
    std::cout << "[5] Os tamanhos prontos mostram a ponta do pincel em uso" << std::endl;
    auto* sizes = c.p.window.findChild<BrushSizeStrip*>();
    c.p.window.GetToolPanelWidget()->BrushPalette().ChooseBrush(ToolId::Brush, -1);
    emit c.p.window.findChild<PieceBank*>()->panelAsked(QStringLiteral("basico"));
    Check(DrawTest::WaitFor([&]() { return !sizes->TipAt(0).isNull(); }, kWaitMs), "a ponta aparece");
    const auto width = [&](int i) { return sizes->TipAt(i).deviceIndependentSize().width(); };
    Check(width(0) < width(2) && width(2) < width(5), "maior conforme o tamanho");
    const QImage before = sizes->TipAt(5).toImage();
    BrushParams soft = c.panel.CurrentParams();
    soft.hardness = soft.hardness > 0.5 ? 0.0 : 1.0;
    emit c.panel.paramsChanged(soft);
    Check(DrawTest::WaitFor([&]() { return sizes->TipAt(5).toImage() != before; }, kWaitMs), "mudar a dureza muda a ponta");
}

void TakeShots(Column& c) {
    if (!qEnvironmentVariableIsSet("DRAW_TEST_SHOTS")) {
        return;
    }
    const auto& presets = BrushManager::Instance().Presets();
    for (size_t i = 0; i < presets.size(); i += 7) {
        c.strip.PlaceFavorite(BrushPresetKey(presets[i]), -1);
    }
    for (const auto& [name, theme] : {std::pair{"escuro", ThemePresets::DrawDark()}, std::pair{"claro", ThemePresets::DrawLight()}}) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
        emit c.p.window.findChild<PieceBank*>()->panelAsked(QStringLiteral("pinceis"));
        DrawTest::WaitFor([]() { return false; }, kPictureMs);
        Shot(c.p.window, QStringLiteral("favoritos_") + name);
    }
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
    {
        Column c("essencial");
        const QStringList ids = SomeBrushes(3);
        TestMarking(c, ids);
        TestUsing(c, ids);
        TestOrder(c, ids);
        TestRemoving(c, ids);
        TestTips(c);
        TakeShots(c);
    }
    std::cout << (g_failures == 0 ? "todos os testes passaram" : "houve falhas") << std::endl;
    return g_failures == 0 ? 0 : 1;
}
