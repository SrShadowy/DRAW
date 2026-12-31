// F67 — o pincel na barra: o botão do pincel em uso, a janelinha de trocar e os atalhos dos favoritos.
#include "../src/ui/brush/brush_sample.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/interface/brush_adjust.hpp"
#include "../src/ui/interface/brush_chip.hpp"
#include "../src/ui/interface/brush_picker.hpp"
#include "../src/ui/interface/brush_strip.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_spec.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QDir>
#include <QImage>
#include <QLineEdit>
#include <QMouseEvent>
#include <QSlider>
#include <QTemporaryDir>
#include <QToolButton>
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>

using namespace Draw;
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

void Shot(QWidget& widget, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        widget.grab().save(QDir(folder).filePath("pincel_" + name + ".png"));
    }
}

void Click(QWidget& target, const QPoint& at) {
    const QPointF global = target.mapToGlobal(QPointF(at));
    QMouseEvent press(QEvent::MouseButtonPress, at, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&target, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&target, &release);
}

std::vector<QToolButton*> Shortcuts(const BrushStrip& strip) {
    std::vector<QToolButton*> shown;
    for (QToolButton* button : strip.findChildren<QToolButton*>()) {
        if (button->isVisible() && button->isCheckable()) {
            shown.push_back(button);
        }
    }
    return shown;
}

struct Bar {
    ToolPanelWidget& panel;
    BrushChip& chip;
    BrushStrip& strip;

    [[nodiscard]] BrushPicker* Open() const {
        chip.click();
        BrushPicker* picker = chip.Picker();
        const bool drawn = picker && WaitUntil([picker]() {
            return std::none_of(picker->Cards().begin(), picker->Cards().end(),
                                [](const BrushCard* card) { return card->IsWaiting(); });
        });
        Check(drawn, "a janelinha abre e todos os traços aparecem");
        return drawn ? picker : nullptr;
    }
    [[nodiscard]] static BrushCard* FirstPreset(const BrushPicker& picker) {
        const auto found = std::find_if(picker.Cards().begin(), picker.Cards().end(), [](const BrushCard* card) {
            return !card->Brush().preset_id.isEmpty() && !card->isChecked();
        });
        return found == picker.Cards().end() ? nullptr : *found;
    }
};

void TestChoosing(const Bar& bar) {
    std::cout << "[1] Trocar de pincel pela janelinha" << std::endl;
    BrushPicker* picker = bar.Open();
    BrushCard* card = picker ? Bar::FirstPreset(*picker) : nullptr;
    Check(card != nullptr, "há pincéis para escolher");
    if (!card) {
        return;
    }
    const QString id = card->Brush().preset_id;
    Click(*card, QPoint(card->width() / 3, card->height() - 10));
    Check(QString::fromStdString(bar.panel.ActivePresetId()) == id, "o clique escolhe o pincel");
    Check(WaitUntil([&bar]() { return bar.chip.Picker() == nullptr; }), "e fecha a janelinha");
    const QString name = bar.panel.BrushPalette().ActiveBrush().display_name;
    Check(WaitUntil([&]() { return bar.chip.accessibleName().contains(name); }), "o botão passa a dizer o nome dele");
}

void TestSearch(const Bar& bar) {
    std::cout << "[2] Busca" << std::endl;
    BrushPicker* picker = bar.Open();
    if (!picker) {
        return;
    }
    const size_t all = picker->Cards().size();
    auto* search = picker->findChild<QLineEdit*>();
    search->setText("agua");
    const auto& cards = picker->Cards();
    Check(!cards.empty() && cards.size() < all && cards[0]->Brush().display_name == QString::fromUtf8("Água"),
          "a busca sem acento acha a Água e esconde o resto");
    search->setText("zzzz");
    Check(cards.empty(), "nada com esse nome");
    search->clear();
    Check(cards.size() == all, "limpar traz todos de volta");
    picker->close();
    QApplication::processEvents();
}

void TestFavorites(const Bar& bar) {
    std::cout << "[3] Estrela: o favorito vira atalho na barra" << std::endl;
    bar.panel.GetToolStrip()->SetFavorites({});
    QApplication::processEvents();
    Check(Shortcuts(bar.strip).empty(), "sem favoritos, sem atalhos");
    BrushPicker* picker = bar.Open();
    BrushCard* card = picker ? Bar::FirstPreset(*picker) : nullptr;
    if (!card) {
        Check(false, "há pincel para marcar");
        return;
    }
    const QString id = card->Brush().preset_id;
    const std::string before = bar.panel.ActivePresetId();
    Click(*card, card->StarRect().center());
    Check(bar.panel.GetToolStrip()->Favorites() == std::vector<QString>{id}, "a estrela marca o favorito");
    Check(bar.panel.ActivePresetId() == before && picker->isVisible(), "sem trocar de pincel nem fechar");
    Shot(*picker, "janelinha");
    picker->close();
    bar.panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();
    const auto shortcuts = Shortcuts(bar.strip);
    Check(shortcuts.size() == 1, "o atalho continua lá com outra ferramenta");
    if (!shortcuts.empty()) {
        shortcuts[0]->click();
        Check(QString::fromStdString(bar.panel.ActivePresetId()) == id && shortcuts[0]->isChecked(),
              "um toque volta para o pincel favorito");
    }
    bar.panel.GetToolStrip()->RemoveFavorite(id);
    Check(Shortcuts(bar.strip).empty(), "tirar dos favoritos tira da barra");
}

void TestManyDocuments(StartMain& window, const Bar& bar) {
    std::cout << "[4] Muitos documentos abertos: as abas rolam e os favoritos ficam" << std::endl;
    std::vector<QString> favorites;
    for (const BrushCellWidget::Content& brush : bar.panel.BrushPalette().TopicBrushes(QString(), QString())) {
        if (!brush.preset_id.isEmpty()) {
            favorites.push_back(brush.preset_id);
        }
    }
    bar.panel.GetToolStrip()->SetFavorites(favorites);
    bar.panel.GetToolStrip()->PlaceFavorite(favorites.front(), 0);
    auto* tabs = window.findChild<DocTabBar*>("DocTabBar");
    const QSignalBlocker quiet(tabs);
    const int documents = tabs->count();
    for (int i = 0; i < 12; ++i) {
        tabs->addTab(QString("Desenho %1.draw").arg(i));
    }
    for (const int width : {1366, 1600, 1920}) {
        window.resize(width, 1000);
        QApplication::processEvents();
        const size_t least = width >= 1900 ? 2 : width >= 1600 ? 1 : 0;
        Check(Shortcuts(bar.strip).size() >= least && tabs->width() >= 200,
              QString("%1 px: %2 favoritos, abas com %3 px").arg(width).arg(Shortcuts(bar.strip).size()).arg(tabs->width()));
        Check(bar.chip.isVisible(), "o pincel em uso continua na barra");
        Shot(window, QString("muitos_%1").arg(width));
    }
    while (tabs->count() > documents) {
        tabs->removeTab(tabs->count() - 1);
    }
    QApplication::processEvents();
}

void TestOtherTools(const Bar& bar) {
    std::cout << "[5] Ferramenta que não pinta" << std::endl;
    bar.panel.SelectTool(ToolId::Hand);
    BrushPicker* picker = bar.Open();
    if (picker) {
        Check(Bar::FirstPreset(*picker) != nullptr, "a janelinha oferece todos os pincéis");
        picker->close();
    }
    bar.panel.SelectTool(ToolId::Brush);
    QApplication::processEvents();
}

void TestSamples(const Bar& bar) {
    std::cout << "[6] Todo pincel deixa um traço visível na amostra" << std::endl;
    for (const BrushCellWidget::Content& brush : bar.panel.BrushPalette().TopicBrushes(QString(), QString())) {
        const std::optional<BrushParams> params = bar.panel.StrokeParamsOf(brush);
        Check(params.has_value(), brush.display_name + ": tem traço");
        if (!params) {
            continue;
        }
        const QImage sample = BrushSample(*params, QSize(132, 30), Qt::white, 1).toImage();
        int inked = 0;
        for (int y = 0; y < sample.height(); ++y) {
            for (int x = 0; x < sample.width(); ++x) {
                inked += qAlpha(sample.pixel(x, y)) > 40 ? 1 : 0;
            }
        }
        Check(inked > 100 && inked < sample.width() * sample.height() * 3 / 4,
              QString("%1: %2 pontos de tinta").arg(brush.display_name).arg(inked));
    }
}

void TestAdvanced(const LiveShell& shell, const Bar& bar) {
    std::cout << "[7] Ajustes avançados abre os ajustes do pincel" << std::endl;
    BrushPicker* picker = bar.Open();
    auto* more = picker ? picker->findChild<QToolButton*>("brushPickerAdvanced") : nullptr;
    if (!more) {
        Check(false, "há o botão");
        return;
    }
    more->click();
    Check(WaitUntil([&shell]() { return shell.IsOpen(ZoneId::Left2); }), "a gaveta com o Básico abre");
}

void TestAdjust(const Bar& bar) {
    std::cout << "[8] Ajustes do pincel dentro da janelinha" << std::endl;
    BrushPicker* picker = bar.Open();
    auto* adjust = picker ? picker->findChild<BrushAdjust*>() : nullptr;
    const QList<QSlider*> sliders = adjust ? adjust->findChildren<QSlider*>() : QList<QSlider*>();
    Check(sliders.size() == 2, "tamanho mínimo e dureza");
    if (sliders.size() == 2) {
        const double hardness = bar.panel.CurrentParams().hardness;
        sliders[1]->setValue(hardness > 0.5 ? 20 : 80);
        Check(std::abs(bar.panel.CurrentParams().hardness - (hardness > 0.5 ? 0.2 : 0.8)) < 0.001, "o deslizante muda o pincel de verdade");
        Check(picker->isVisible(), "e a janelinha continua aberta");
        sliders[1]->setValue(static_cast<int>(std::lround(hardness * 100)));
    }
    if (picker) {
        Check(picker->findChild<QToolButton*>("brushPickerEditor") == nullptr || !bar.panel.ActivePresetId().empty(),
              "editor só para pincel que tem editor");
        Check(picker->height() <= 640, QString("cabe numa tela baixa (%1 px)").arg(picker->height()));
        picker->close();
        QApplication::processEvents();
    }
    bar.panel.SelectTool(ToolId::Hand);
    picker = bar.Open();
    Check(picker && !picker->findChild<BrushAdjust*>(), "ferramenta sem traço não mostra ajustes");
    if (picker) {
        picker->close();
    }
    bar.panel.SelectTool(ToolId::Brush);
    QApplication::processEvents();
}

// 1: há tinta clara no lugar do traço; 0: há tinta escura.
int InkOf(QWidget& chip) {
    const QImage shot = chip.grab().toImage();
    const QColor middle = shot.pixelColor(shot.width() / 5, shot.height() / 2);
    return middle.lightness() / 128;
}

void TestThemes(StartMain& window, const Bar& bar) {
    for (const ThemeSpec& theme : {ThemePresets::DrawDark(), ThemePresets::DrawLight()}) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
        bar.panel.GetToolStrip()->SetFavorites({});
        const auto brushes = bar.panel.BrushPalette().TopicBrushes(QString(), QString());
        for (size_t i = 1; i < brushes.size() && i < 6; ++i) {
            bar.panel.GetToolStrip()->PlaceFavorite(brushes[i].preset_id, -1);
        }
        BrushPicker* picker = bar.Open();
        const QString name = QString(theme.colors.surface.window).remove('#');
        Check(WaitUntil([&]() { return InkOf(bar.chip) == QColor(theme.colors.text.primary).lightness() / 128; }),
              "o traço do botão acompanha o tema " + name);
        Shot(window, name);
        if (picker) {
            Shot(*picker, "janelinha_" + name);
            picker->close();
        }
        QApplication::processEvents();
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
    StartMain window;
    LiveShell* shell = InstallInterface(window, "estudio");
    window.resize(1920, 1000);
    window.show();
    QApplication::processEvents();
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    panel.SelectTool(ToolId::Brush);
    auto* chip = window.findChild<BrushChip*>();
    auto* strip = window.findChild<BrushStrip*>();
    Check(chip && strip && chip->isVisible(), "o pincel em uso e os favoritos estão na barra");
    if (shell && chip && strip) {
        const Bar bar{panel, *chip, *strip};
        TestChoosing(bar);
        TestSearch(bar);
        TestFavorites(bar);
        TestManyDocuments(window, bar);
        TestOtherTools(bar);
        TestAdjust(bar);
        TestSamples(bar);
        TestAdvanced(*shell, bar);
        TestThemes(window, bar);
    }
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
