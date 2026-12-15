// Partes do pincel em painéis próprios: Estabilizador, Básico e Mais saem do painel Ferramentas e
// viram QDockWidget. Confere o arranjo de fábrica, o aviso quando a ferramenta não usa pincel, os
// controles ainda mandando no pincel, abas e fechar/reabrir pelo menu, "Arrumar painéis como de
// fábrica", o TAB (modo imersivo), o arranjo voltando depois de reabrir o programa e um layout
// antigo (sem os painéis novos) abrindo com eles no lugar de fábrica.
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_page.hpp"
#include "../src/ui/workspace/workspace_layout_store.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLabel>
#include <QMenu>
#include <QMetaObject>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <array>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 1280;
constexpr int kTestWindowHeight = 860;
constexpr int kSaveSettleMs = Draw::kLayoutSaveDebounceMs * 3;
constexpr int kBrushSizeSliderMax = 1000;   // Tamanho do pincel (escala log)
constexpr std::array<ToolPanelPart, kToolPanelPartCount> kParts{
    ToolPanelPart::Stabilizer, ToolPanelPart::Basic, ToolPanelPart::More};

void PumpFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

void ResetLayoutFiles() {
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
}

void ShowWindow(StartMain& window) {
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
}

// O controle (slider, combo) está dentro do painel `dock`.
bool LivesIn(const QWidget* widget, const QDockWidget* dock) {
    return widget && dock && dock->isAncestorOf(widget);
}

QSlider* SliderWithMaximum(QDockWidget* dock, int maximum) {
    for (QSlider* slider : dock->findChildren<QSlider*>()) {
        if (slider->maximum() == maximum) {
            return slider;
        }
    }
    return nullptr;
}

QAction* PanelsMenuAction(StartMain& window, QDockWidget* dock) {
    auto* menu = window.findChild<QMenu*>("menuPaineis");
    assert(menu);
    for (QAction* action : menu->actions()) {
        if (action == dock->toggleViewAction()) {
            return action;
        }
    }
    return nullptr;
}

// Teste 1 — arranjo de fábrica: três painéis novos na coluna da esquerda, com os controles certos.
void TestFactoryArrangement() {
    std::cout << "[1] painéis do pincel no arranjo de fábrica..." << std::endl;
    ResetLayoutFiles();
    StartMain window;
    ShowWindow(window);

    const std::array<const char*, kToolPanelPartCount> titles{"Estabilizador", "Básico", "Mais"};
    for (std::size_t i = 0; i < kParts.size(); ++i) {
        QDockWidget* dock = window.BrushPartDock(kParts[i]);
        assert(dock && dock->isVisible() && !dock->isFloating());
        assert(dock->windowTitle() == QString::fromUtf8(titles[i]));
        assert(window.dockWidgetArea(dock) == Qt::LeftDockWidgetArea);
        assert(dock->findChild<ToolPanelPage*>());
    }
    // Empilhados embaixo do Ferramentas, na ordem Estabilizador, Básico, Mais.
    int previous_y = window.findChild<QDockWidget*>("DockTool")->geometry().top();
    for (ToolPanelPart part : kParts) {
        const int y = window.BrushPartDock(part)->geometry().top();
        assert(y > previous_y);
        previous_y = y;
    }

    QDockWidget* stabilizer = window.BrushPartDock(ToolPanelPart::Stabilizer);
    QDockWidget* basic = window.BrushPartDock(ToolPanelPart::Basic);
    QDockWidget* more = window.BrushPartDock(ToolPanelPart::More);
    assert(stabilizer->findChild<QComboBox*>());
    constexpr int kSpacingSliderMax = 200;    // Espaçamento (%)
    assert(SliderWithMaximum(basic, kBrushSizeSliderMax));
    assert(SliderWithMaximum(more, kSpacingSliderMax));
    assert(!LivesIn(SliderWithMaximum(basic, kBrushSizeSliderMax), window.findChild<QDockWidget*>("DockTool")));
}

// Teste 2 — ferramenta sem pincel: os painéis ficam e mostram o aviso; o pincel devolve os controles.
// Os controles num painel próprio continuam mandando no pincel.
void TestPlaceholderAndControls() {
    std::cout << "[2] aviso sem pincel e controles ligados ao pincel..." << std::endl;
    ResetLayoutFiles();
    StartMain window;
    ShowWindow(window);
    auto* panel = window.findChild<ToolPanelWidget*>();
    assert(panel);

    // Mão: nenhuma opção. Os três painéis ficam no lugar, com o aviso.
    panel->SelectTool(ToolId::Hand);
    QApplication::processEvents();
    for (ToolPanelPart part : kParts) {
        QDockWidget* dock = window.BrushPartDock(part);
        assert(dock->isVisible());
        assert(panel->Page(part)->EmptyLabel()->isVisible());
        assert(!panel->Page(part)->IsActive());
    }

    // Balde: as opções dele aparecem no Básico (Estabilizador e Mais seguem com o aviso).
    panel->SelectTool(ToolId::Bucket);
    QApplication::processEvents();
    QDockWidget* basic_dock = window.BrushPartDock(ToolPanelPart::Basic);
    assert(panel->Page(ToolPanelPart::Basic)->IsActive());
    assert(!panel->Page(ToolPanelPart::Basic)->EmptyLabel()->isVisible());
    bool bucket_combo_in_basic = false;
    for (QComboBox* combo : basic_dock->findChildren<QComboBox*>()) {
        bucket_combo_in_basic = bucket_combo_in_basic || combo->isVisible();
    }
    assert(bucket_combo_in_basic);
    for (QSlider* slider : basic_dock->findChildren<QSlider*>()) {
        assert(slider->maximum() != kBrushSizeSliderMax || !slider->isVisible());   // pincel escondido
    }
    assert(panel->Page(ToolPanelPart::Stabilizer)->EmptyLabel()->isVisible());
    assert(panel->Page(ToolPanelPart::More)->EmptyLabel()->isVisible());

    panel->SelectTool(ToolId::Pen);
    QApplication::processEvents();
    for (ToolPanelPart part : kParts) {
        assert(!panel->Page(part)->EmptyLabel()->isVisible());
        assert(panel->Page(part)->IsActive());
    }

    constexpr int kHardnessPercent = 37;
    constexpr int kPercentSliderMax = 100;
    QDockWidget* basic = window.BrushPartDock(ToolPanelPart::Basic);
    // Dureza é o último slider visível de 0..100 do Básico (Tam. Mínimo, Densidade, Dens. Mínima,
    // Dureza); as opções escondidas do balde também moram nele.
    QSlider* hardness = nullptr;
    for (QSlider* slider : basic->findChildren<QSlider*>()) {
        if (slider->maximum() == kPercentSliderMax && slider->isVisible()) {
            hardness = slider;
        }
    }
    assert(hardness);
    hardness->setValue(kHardnessPercent);
    QApplication::processEvents();
    assert(static_cast<int>(panel->CurrentParams().hardness * kPercentSliderMax + 0.5) == kHardnessPercent);
}

// Teste 3 — abas, fechar e reabrir pelo menu Visualização → Painéis, e o arranjo de fábrica.
void TestTabsMenuAndFactory() {
    std::cout << "[3] abas, menu Painéis e arranjo de fábrica..." << std::endl;
    ResetLayoutFiles();
    StartMain window;
    ShowWindow(window);
    QDockWidget* basic = window.BrushPartDock(ToolPanelPart::Basic);
    QDockWidget* more = window.BrushPartDock(ToolPanelPart::More);
    QDockWidget* stabilizer = window.BrushPartDock(ToolPanelPart::Stabilizer);

    window.tabifyDockWidget(basic, more);
    QApplication::processEvents();
    assert(window.tabifiedDockWidgets(basic).contains(more));

    QAction* toggle = PanelsMenuAction(window, stabilizer);
    assert(toggle && toggle->isChecked());
    toggle->trigger();
    QApplication::processEvents();
    assert(!stabilizer->isVisible() && !toggle->isChecked());
    toggle->trigger();
    QApplication::processEvents();
    assert(stabilizer->isVisible());

    stabilizer->hide();
    basic->setFloating(true);
    QApplication::processEvents();
    auto* arrange = window.findChild<QAction*>("actionArrumarPaineis");
    assert(arrange);
    arrange->trigger();
    QApplication::processEvents();
    assert(stabilizer->isVisible());
    assert(!basic->isFloating());
    assert(!window.tabifiedDockWidgets(basic).contains(more));
    for (ToolPanelPart part : kParts) {
        assert(window.dockWidgetArea(window.BrushPartDock(part)) == Qt::LeftDockWidgetArea);
    }
}

// Teste 4 — TAB esconde e devolve os painéis novos como os outros.
void TestImmersiveMode() {
    std::cout << "[4] TAB esconde e devolve os painéis do pincel..." << std::endl;
    ResetLayoutFiles();
    StartMain window;
    ShowWindow(window);
    QDockWidget* more = window.BrushPartDock(ToolPanelPart::More);
    more->hide();
    QApplication::processEvents();

    const bool toggled = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    assert(toggled);
    QApplication::processEvents();
    for (ToolPanelPart part : kParts) {
        assert(!window.BrushPartDock(part)->isVisible());
    }
    const bool restored = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    assert(restored);
    QApplication::processEvents();
    assert(window.BrushPartDock(ToolPanelPart::Basic)->isVisible());
    assert(!more->isVisible());   // escondido antes do TAB continua escondido
}

// Teste 5 — o arranjo volta ao reabrir o programa; um layout antigo (sem os painéis novos) abre
// com eles no lugar de fábrica.
void TestRestartAndOldLayout() {
    std::cout << "[5] arranjo volta ao reabrir; layout antigo abre com os painéis de fábrica..." << std::endl;
    ResetLayoutFiles();
    QByteArray old_state;
    {
        StartMain window;
        ShowWindow(window);
        window.tabifyDockWidget(window.BrushPartDock(ToolPanelPart::Basic),
                                window.BrushPartDock(ToolPanelPart::More));
        QApplication::processEvents();
        PumpFor(kSaveSettleMs);
        window.close();
        QApplication::processEvents();
    }
    {
        StartMain window;
        ShowWindow(window);
        QDockWidget* basic = window.BrushPartDock(ToolPanelPart::Basic);
        assert(window.tabifiedDockWidgets(basic).contains(window.BrushPartDock(ToolPanelPart::More)));

        // Layout de antes desta versão: o estado do Qt não conhece os painéis do pincel.
        for (ToolPanelPart part : kParts) {
            window.removeDockWidget(window.BrushPartDock(part));
        }
        old_state = window.saveState();
    }
    {
        StartMain window;
        ShowWindow(window);
        assert(window.restoreState(old_state));
        QApplication::processEvents();
        for (ToolPanelPart part : kParts) {
            QDockWidget* dock = window.BrushPartDock(part);
            assert(dock->isVisible() && !dock->isFloating());
            assert(window.dockWidgetArea(dock) == Qt::LeftDockWidgetArea);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    TestFactoryArrangement();
    TestPlaceholderAndControls();
    TestTabsMenuAndFactory();
    TestImmersiveMode();
    TestRestartAndOldLayout();
    std::cout << "ToolPanelDocksUi: OK" << std::endl;
    return 0;
}
