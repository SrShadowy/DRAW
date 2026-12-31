// F67 — Pincéis, Camadas e Cor nas interfaces por zonas: travas em botões, efeitos em menus, cadeado na linha e
// as cores recentes embaixo da roda. A janela encaixada de sempre fica como era.
#include "../src/ui/brush/brush_palette_widget.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_sliders_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/color/recent_color_strip.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/interface/piece_bank.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_spec.hpp"
#include "../src/ui/tool_panels/brush_size_strip.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <cmath>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kSettleMs = 60;
constexpr int kWaitMs = 5000;
constexpr int kDrawerMs = 600;   // só nas imagens: a gaveta termina de deslizar
int failures = 0;

void Check(bool ok, const char* what) {
    std::cout << (ok ? "  ok: " : "  FALHOU: ") << what << std::endl;
    failures += ok ? 0 : 1;
}

void Settle() {
    DrawTest::WaitFor([]() { return false; }, kSettleMs);
}

QToolButton* Chip(QWidget& bar, const QString& text) {
    for (QToolButton* button : bar.findChildren<QToolButton*>()) {
        if (button->text() == text) {
            return button;
        }
    }
    return nullptr;
}

QPushButton* LockOf(LayerPanelWidget& panel, int row) {
    QListWidget& list = *panel.GetListLayers();
    return list.itemWidget(list.item(row))->findChild<QPushButton*>("layerLockButton");
}

void TestDockedStaysTheSame() {
    std::cout << "[1] Janela encaixada" << std::endl;
    StartMain window;
    LayerPanelWidget& panel = *window.GetLayerPanelWidget();
    Check(!panel.IsClean() && !LockOf(panel, 0), "as linhas são as de sempre");
    Check(panel.findChildren<QCheckBox*>().size() == 4, "as quatro caixas de marcar continuam");
    Check(!window.findChild<RecentColorStrip*>(), "sem fila de cores embaixo da roda");
    Check(!window.findChild<BrushSizeStrip*>(), "sem tamanhos prontos no Básico");
    const auto cells = window.GetToolPanelWidget()->BrushPalette().findChildren<BrushCellWidget*>();
    Check(!cells.isEmpty() && std::none_of(cells.begin(), cells.end(), [](auto* cell) { return cell->WantsStroke(); }),
          "a grade de pincéis continua com ícones");
}

void TestLocks(LayerPanelWidget& panel, CanvasWidget& canvas) {
    std::cout << "[2] Travas em botões" << std::endl;
    auto& bar = *panel.findChild<LayerPropertyBar*>();
    Layer* layer = canvas.GetCanvas()->ActiveLayer();
    QToolButton* alpha = Chip(bar, "Travar Alfa");
    QToolButton* clip = Chip(bar, "Corte");
    QToolButton* reference = Chip(bar, "Referência");
    Check(alpha && clip && reference, "os três botões existem");
    if (!alpha || !clip || !reference) {
        return;
    }
    alpha->click();
    clip->click();
    reference->click();
    Check(layer->IsLockTransparency() && layer->IsClippingGroup() && layer->IsReference(), "cada um liga a sua trava");
    for (int step = 0; step < 3; ++step) {
        canvas.Undo();
    }
    Settle();
    Check(!layer->IsLockTransparency() && !layer->IsClippingGroup() && !layer->IsReference(), "desfazer volta as três");
    Check(!alpha->isChecked() && !clip->isChecked() && !reference->isChecked(), "e apaga os botões");
}

void TestEffects(LayerPanelWidget& panel, CanvasWidget& canvas) {
    std::cout << "[3] Contorno e cor da camada" << std::endl;
    auto& bar = *panel.findChild<LayerPropertyBar*>();
    Layer* layer = canvas.GetCanvas()->ActiveLayer();
    QToolButton* outline = Chip(bar, "Contorno");
    Check(outline && outline->menu(), "o contorno abre um menu");
    auto* on = outline->menu()->findChild<QCheckBox*>();
    const auto sliders = outline->menu()->findChildren<QSlider*>();
    Check(on && sliders.size() == 2 && !outline->menu()->findChildren<QPushButton*>().isEmpty(),
          "nele: ligar, cor, tamanho e dureza");
    on->click();
    Check(layer->Border().Enabled() && outline->isChecked(), "ligar acende o botão da barra");
    sliders.front()->setValue(7);
    Check(qRound(layer->Border().WidthPx()) == 7, "o tamanho chega à camada");
    on->click();
    Check(!layer->Border().Enabled() && !outline->isChecked(), "desligar apaga");
    QToolButton* color = Chip(bar, "Cor da camada");
    QToolButton* use = Chip(*color->menu(), "Usar cor da camada");
    use->click();
    Check(layer->HasLayerColor() && color->isChecked(), "a cor da camada também");
    use->click();
    // Clicar no botão só abre o menu: aceso é o efeito, não o clique.
    QTimer::singleShot(0, outline->menu(), &QMenu::close);
    outline->click();
    Settle();
    Check(!outline->isChecked(), "abrir e fechar o menu não acende o botão");
}

void TestLockButton(LayerPanelWidget& panel, CanvasWidget& canvas) {
    std::cout << "[4] Cadeado da linha" << std::endl;
    panel.OnNewLayerClicked();
    Settle();
    Layer* layer = canvas.GetCanvas()->ActiveLayer();
    QPushButton* lock = LockOf(panel, 0);
    Check(lock && LockOf(panel, 1), "toda linha tem o seu");
    const int steps = canvas.GetCanvas()->LayerCount();
    lock->click();
    Settle();
    Check(layer->IsLocked(), "trava a camada");
    Check(LockOf(panel, 0) && LockOf(panel, 0)->toolTip().startsWith("Destravar"), "a linha mostra que travou");
    canvas.Undo();
    Settle();
    Check(!layer->IsLocked() && static_cast<int>(canvas.GetCanvas()->LayerCount()) == steps, "desfazer destrava");
    Check(LockOf(panel, 0)->toolTip().startsWith("Travar"), "e a linha acompanha");
}

// Travada, ou dentro de pasta travada: o filtro nem abre a janela dele, e diz o motivo.
void TestLockedTakesNoFilter(StartMain& window, LayerPanelWidget& panel, CanvasWidget& canvas) {
    Canvas& document = *canvas.GetCanvas();
    Layer* layer = document.ActiveLayer();
    Layer* folder = document.AddFolder("Travada").get();
    document.SetActiveLayerIndex(static_cast<size_t>(document.FindLayerIndexById(layer->Id())));
    layer->SetParentFolderId(folder->Id());
    int refusals = 0;
    QObject::connect(&panel, &LayerPanelWidget::actionRefused, &window, [&refusals]() { ++refusals; });
    const auto opens = [&window]() {
        bool opened = false;
        QTimer closer;   // sem isto, a janela do filtro prenderia o teste
        QObject::connect(&closer, &QTimer::timeout, &window, [&opened]() {
            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                opened = true;
                dialog->reject();
            }
        });
        closer.start(0);
        window.findChild<QAction*>("actionBrilhoContraste")->trigger();
        return opened;
    };
    folder->SetLocked(true);
    Check(!opens() && refusals == 1, "pasta travada: o filtro não abre e avisa");
    folder->SetLocked(false);
    layer->SetLocked(true);
    Check(!opens() && refusals == 2, "camada travada também");
    layer->SetLocked(false);
    Check(opens() && refusals == 2, "destravada, o filtro abre");
}

void ClickOn(QWidget& widget, const QPoint& at) {
    QMouseEvent press(QEvent::MouseButtonPress, at, widget.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent(&widget, &press);
}

void TestRecentColors(StartMain& window) {
    std::cout << "[5] Cores recentes embaixo da roda" << std::endl;
    auto* strip = window.findChild<RecentColorStrip*>();
    Check(strip && strip->isVisible(), "a fila está à vista");
    if (!strip) {
        return;
    }
    const Color32 blue(20, 60, 200, 255);
    window.SettingsStore().AddRecentColor(blue);
    for (int i = 0; i < 20; ++i) {
        window.SettingsStore().AddRecentColor(Color32(static_cast<uint8_t>(i * 12), 120, 90, 255));
    }
    const int shown = strip->ShownCount();
    Check(shown > 4 && strip->SwatchRect(shown - 1).right() < strip->width(), "só as que cabem na largura");
    window.SettingsStore().AddRecentColor(blue);
    ClickOn(*strip, strip->SwatchRect(1).center());
    Check(window.GetColorWheelWidget()->PrimaryColor() == Color32(19 * 12, 120, 90, 255), "clicar usa a cor");
    ClickOn(*strip, strip->SwatchRect(1).center());
    Check(window.GetColorWheelWidget()->PrimaryColor() == blue, "e ela passa para a frente");
}

// Todas as células à vista já têm o traço (ou o ícone, se não deixam traço)?
bool AllDrawn(const BrushPaletteWidget& palette) {
    const auto cells = palette.findChildren<BrushCellWidget*>();
    return std::none_of(cells.begin(), cells.end(), [](const BrushCellWidget* cell) {
        return cell->WantsStroke() && !cell->visibleRegion().isEmpty();
    });
}

int CountStrokes(const BrushPaletteWidget& palette) {
    const auto cells = palette.findChildren<BrushCellWidget*>();
    return static_cast<int>(std::count_if(cells.begin(), cells.end(), [](auto* cell) { return cell->ShowsStroke(); }));
}

// Como o menu Painéis faz: a gaveta que tem os pincéis abre.
void OpenBrushes(StartMain& window) {
    emit window.findChild<PieceBank*>()->panelAsked(QStringLiteral("pinceis"));
}

void TestBrushStrokes(StartMain& window, LiveShell& shell) {
    std::cout << "[6] Gaveta de pincéis" << std::endl;
    BrushPaletteWidget& palette = window.GetToolPanelWidget()->BrushPalette();
    palette.ChooseBrush(ToolId::Brush, -1);
    Settle();
    Check(CountStrokes(palette) == 0, "fechada, não desenha nada");
    // Presa pelo alfinete: sem o ponteiro em cima, ela se recolheria no meio da conferência.
    InterfaceSpec pinned = shell.Spec();
    pinned.At(ZoneId::Left2).pinned = true;
    shell.SetSpec(pinned);
    Check(DrawTest::WaitFor([&]() { return CountStrokes(palette) > 2 && AllDrawn(palette); }, kWaitMs),
          "aberta, cada pincel mostra o traço");
    auto* list = palette.findChild<QScrollArea*>();
    const int cells = static_cast<int>(palette.findChildren<BrushCellWidget*>().size());
    if (list->verticalScrollBar()->maximum() > 0) {
        list->verticalScrollBar()->setValue(list->verticalScrollBar()->maximum());
        Settle();
        Check(DrawTest::WaitFor([&]() { return CountStrokes(palette) < cells && AllDrawn(palette); }, kWaitMs),
              "rolar solta os que saíram da vista");
        list->verticalScrollBar()->setValue(0);
        Settle();
        DrawTest::WaitFor([&]() { return AllDrawn(palette); }, kWaitMs);
    }
    palette.ChooseBrush(ToolId::Hand, -1);
    palette.ChooseBrush(ToolId::Brush, -1);
}

void TestReadySizes(StartMain& window) {
    std::cout << "[7] Tamanhos prontos" << std::endl;
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    auto* sizes = window.findChild<BrushSizeStrip*>();
    Check(sizes && sizes->isVisible(), "estão no Básico");
    if (!sizes) {
        return;
    }
    for (int i = 0; i < sizes->Count(); ++i) {
        ClickOn(*sizes, sizes->ButtonRect(i).center());
        const bool taken = std::abs(panel.CurrentParams().size - sizes->SizeAt(i)) < 0.01;
        Check(taken && sizes->CurrentIndex() == i, qPrintable(QString("%1 px").arg(sizes->SizeAt(i))));
    }
    panel.SizeSlider()->setValue(ToolPanelWidget::BrushSizeToSlider(33));
    Check(sizes->CurrentIndex() == -1, "outro tamanho apaga o aceso");
    panel.BrushPalette().ChooseBrush(ToolId::Hand, -1);
    Check(!sizes->isVisible(), "a Mão não tem tamanho");
    panel.BrushPalette().ChooseBrush(ToolId::Brush, -1);
    Check(sizes->isVisible(), "o pincel tem");
}

void TestTabs(StartMain& window) {
    std::cout << "[8] Abas da Cor num trilho" << std::endl;
    auto* models = window.findChild<ColorSlidersWidget*>()->findChild<QTabWidget*>();
    for (QTabWidget* tabs : {window.findChild<QTabWidget*>("colorTabs"), models}) {
        const QTabBar& bar = *tabs->tabBar();
        const QRect last = bar.tabRect(bar.count() - 1);
        Check(bar.width() >= tabs->width() - 4 && last.right() >= bar.width() - 4, "repartem a largura toda");
        Check(!bar.tabButton(bar.count() - 1, QTabBar::RightSide), "sem botão espremido na aba");
    }
}

void TakeShots(StartMain& window, LiveShell& shell) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (folder.isEmpty()) {
        return;
    }
    LayerPanelWidget& panel = *window.GetLayerPanelWidget();
    panel.OnAddFolderClicked();
    panel.OnNewLayerClicked();
    LockOf(panel, 1)->click();
    for (const char* look : {"estudio", "essencial"}) {
        for (const bool light : {false, true}) {
            shell.SetSpec(*FindFactory(QLatin1String(look)));
            Theme::SetActive(light ? ThemePresets::DrawLight() : ThemePresets::DrawDark());
            Theme::ApplyToOpenApplication();
            Settle();
            const QString name = QString("painel_%1_%2").arg(QLatin1String(look), light ? "claro" : "escuro");
            OpenBrushes(window);
            DrawTest::WaitFor([&]() { return AllDrawn(window.GetToolPanelWidget()->BrushPalette()); }, kWaitMs);
            DrawTest::WaitFor([]() { return false; }, kDrawerMs);
            window.grab().save(QDir(folder).filePath(name + ".png"));
            auto& bar = *panel.findChild<LayerPropertyBar*>();
            for (const auto& [text, file] : {std::pair("Contorno", "_contorno"), std::pair("Cor da camada", "_cor")}) {
                QMenu* menu = Chip(bar, text)->menu();
                menu->popup(QPoint(0, 0));
                Settle();
                menu->grab().save(QDir(folder).filePath(name + file + ".png"));
                menu->close();
            }
        }
    }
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
    TestDockedStaysTheSame();
    StartMain window;
    LiveShell* shell = InstallInterface(window, "essencial");
    window.resize(1600, 1000);
    window.show();
    Settle();
    Check(shell != nullptr, "a interface foi montada");
    if (shell) {
        LayerPanelWidget& panel = *window.GetLayerPanelWidget();
        CanvasWidget& canvas = *window.GetCanvasWidget();
        TestLocks(panel, canvas);
        TestEffects(panel, canvas);
        TestLockButton(panel, canvas);
        TestLockedTakesNoFilter(window, panel, canvas);
        TestRecentColors(window);
        TestTabs(window);
        TestBrushStrokes(window, *shell);
        TestReadySizes(window);
        TakeShots(window, *shell);
    }
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
