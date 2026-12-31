// F67 — a barra muda com a ferramenta: o que não serve some e entram as opções dela, espelhadas do painel.
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/interface/tool_options.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_spec.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSlider>
#include <QTemporaryDir>
#include <QToolButton>
#include <algorithm>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kSettleMs = 60;
int failures = 0;

void Check(bool ok, const QString& what) {
    std::cout << (ok ? "  ok: " : "  FALHOU: ") << what.toStdString() << std::endl;
    failures += ok ? 0 : 1;
}

struct Bar {
    StartMain& window;
    LiveShell& shell;
    ToolPanelWidget& panel;
    ZoneId zone;

    void Pick(ToolId tool) const {
        panel.BrushPalette().ChooseBrush(tool, -1);
        Settle();
    }
    // A barra se arruma na volta do laço de eventos.
    static void Settle() {
        DrawTest::WaitFor([]() { return false; }, kSettleMs);
    }
    // Só os ajustes do pincel e os da ferramenta.
    [[nodiscard]] QStringList Shown() const {
        QStringList ids;
        for (const ZoneFrame::ShownPiece& piece : shell.Frame(zone).Pieces()) {
            const bool changes = QStringList{"tam", "opa", "suav", "ferr"}.contains(piece.id);
            if (changes && piece.widget && piece.widget->isVisible() && piece.widget->width() > 0) {
                ids << piece.id;
            }
        }
        return ids;
    }
    [[nodiscard]] ToolOptions& Options() const { return *window.findChild<ToolOptions*>(); }
    [[nodiscard]] QComboBox* Combo(const QString& name) const { return Find<QComboBox>(name); }
    [[nodiscard]] QSlider* Slider(const QString& name) const { return Find<QSlider>(name); }
    [[nodiscard]] QToolButton* Button(const QString& name) const { return Find<QToolButton>(name); }

    void Shot(const QString& name) const {
        const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
        if (!folder.isEmpty()) {
            shell.Frame(zone).parentWidget()->grab(shell.ZoneRect(zone)).save(QDir(folder).filePath("ferr_" + name + ".png"));
        }
    }

private:
    template <typename Widget>
    [[nodiscard]] Widget* Find(const QString& name) const {
        for (Widget* widget : Options().findChildren<Widget*>()) {
            if (widget->isVisible() && widget->accessibleName() == name) {
                return widget;
            }
        }
        return nullptr;
    }
};

void Choose(QComboBox& combo, int index) {
    combo.setCurrentIndex(index);
    emit combo.activated(index);   // como o clique na lista
    Bar::Settle();
}

void TestWhatShows(const Bar& bar) {
    std::cout << "[1] Cada ferramenta mostra o que usa" << std::endl;
    const QRect canvas = bar.shell.CenterRect();
    const QStringList brush{"tam", "opa", "suav"};
    const std::vector<std::pair<ToolId, QStringList>> expected{
        {ToolId::Brush, brush},
        {ToolId::SelectRect, {"ferr"}},
        {ToolId::SelectPen, {"tam", "ferr"}},
        {ToolId::Bucket, {"ferr"}},
        {ToolId::Gradient, {"ferr"}},
        {ToolId::Move, {"ferr"}},
        {ToolId::Hand, {"ferr"}},
        {ToolId::Eyedropper, {"ferr"}},
        {ToolId::Ruler, {"ferr"}},
        {ToolId::Liquify, {"tam", "ferr"}},
        {ToolId::Shape, {"tam", "ferr"}},
        {ToolId::Eraser, brush},
    };
    for (const auto& [tool, pieces] : expected) {
        bar.Pick(tool);
        const QString name = BrushPaletteWidget::GetToolShortName(tool);
        Check(bar.Shown() == pieces, name + ": " + bar.Shown().join(' '));
        Check(bar.shell.CenterRect() == canvas, name + ": o desenho não sai do lugar");
        Check(bar.shell.Frame(bar.zone).OverflowPieces().isEmpty(), name + ": cabe tudo na barra");
    }
}

void TestSiblings(const Bar& bar) {
    std::cout << "[2] Trocar de ferramenta irmã pela barra" << std::endl;
    bar.Pick(ToolId::SelectRect);
    QToolButton* wand = bar.Button(BrushPaletteWidget::GetToolShortName(ToolId::SelectWand));
    Check(wand && !wand->isChecked(), "há a varinha, apagada");
    if (wand) {
        wand->click();
        Bar::Settle();
    }
    Check(bar.panel.CurrentToolId() == ToolId::SelectWand, "o clique escolhe a varinha");
    wand = bar.Button(BrushPaletteWidget::GetToolShortName(ToolId::SelectWand));
    Check(wand && wand->isChecked() && bar.Slider("Tolerância"), "ela fica acesa, com a tolerância ao lado");
    if (wand) {
        wand->click();
        Check(wand->isChecked(), "clicar de novo não a apaga");
    }
}

void TestMirrors(const Bar& bar) {
    std::cout << "[3] Mexer na barra mexe no painel, e o contrário" << std::endl;
    bar.Pick(ToolId::Bucket);
    BucketSettings heard;
    QObject::connect(&bar.panel, &ToolPanelWidget::bucketOptionsChanged, &bar.Options(),
                     [&heard](const BucketSettings& settings) { heard = settings; });
    QSlider* tolerance = bar.Slider("Tolerância");
    tolerance->setValue(77);
    Check(heard.tolerance == 77, "a tolerância da barra chega ao balde");
    Check(tolerance == bar.Slider("Tolerância"), "e o deslizante é o mesmo depois (dá para arrastar)");
    Choose(*bar.Combo("Modo"), 3);
    Check(heard.gesture == BucketGesture::Shape && !bar.Slider("Tolerância"), "forma à mão dispensa a tolerância");
    BucketSettings outside;
    outside.source = BucketSource::ReferenceLayers;
    outside.tolerance = 12;
    bar.panel.SetBucketOptions(outside);
    Bar::Settle();
    Check(bar.Slider("Tolerância") && bar.Slider("Tolerância")->value() == 12, "ajuste de fora aparece na barra");
    Check(bar.Combo("Detectar em")->currentData().toInt() == static_cast<int>(BucketSource::ReferenceLayers),
          "e a origem também");
    QObject::disconnect(&bar.panel, &ToolPanelWidget::bucketOptionsChanged, &bar.Options(), nullptr);
}

void TestQuietCombos(const Bar& bar) {
    std::cout << "[4] Listas que só ouvem a escolha da pessoa" << std::endl;
    bar.Pick(ToolId::Ruler);
    SymmetrySettings symmetry;
    QObject::connect(&bar.panel, &ToolPanelWidget::symmetryChanged, &bar.window,
                     [&symmetry](const SymmetrySettings& settings) { symmetry = settings; });
    Choose(*bar.Combo("Simetria"), 1);
    Check(symmetry.mode == SymmetryMode::LeftRight, "a simetria liga pela barra");
    bar.panel.SetSymmetry({});
    Check(bar.Combo("Simetria")->currentIndex() == 0, "desligada pelo menu, a barra acompanha");
    Choose(*bar.Combo("Simetria"), 0);
    QObject::disconnect(&bar.panel, &ToolPanelWidget::symmetryChanged, &bar.window, nullptr);
    bar.Pick(ToolId::Gradient);
    QComboBox* presets = bar.Combo("Degradê");
    Check(presets && presets->count() == bar.panel.GradientOptions()->PresetCombo()->count(), "os degradês estão na barra");
    Choose(*presets, presets->count() - 1);
    Check(presets->currentText() == bar.panel.GradientOptions()->PresetCombo()->currentText(), "e a escolha é a mesma");
    bar.Pick(ToolId::Shape);
    Choose(*bar.Combo("Forma"), 0);
    Check(!bar.Combo("Pintar"), "a linha não oferece preenchimento");
    Choose(*bar.Combo("Forma"), 1);
    Check(bar.Combo("Pintar") != nullptr, "o retângulo oferece");
}

void TestLinework(const Bar& bar) {
    std::cout << "[5] Linework" << std::endl;
    bar.Pick(ToolId::LineworkPen);
    int weight = 0;
    QObject::connect(&bar.panel, &ToolPanelWidget::lineworkWeightChanged, &bar.window, [&weight](int px) { weight = px; });
    QSlider* slider = bar.Slider("Espessura");
    Check(slider != nullptr, "a caneta tem espessura");
    if (slider) {
        slider->setValue(9);
        Check(weight == 9, "e ela chega à ferramenta");
    }
    QObject::disconnect(&bar.panel, &ToolPanelWidget::lineworkWeightChanged, &bar.window, nullptr);
    bar.Pick(ToolId::LineworkEraser);
    Check(bar.Combo("Borracha apaga") && !bar.Slider("Espessura"), "a borracha mostra o que ela apaga");
}

void TestMore(const Bar& bar) {
    std::cout << "[6] Todas as opções" << std::endl;
    bar.Pick(ToolId::Hand);
    const auto offers_more = [&bar]() {   // os botões trocados só são apagados na volta do laço de eventos
        const auto buttons = bar.Options().findChildren<QToolButton*>("toolOptionsMore");
        return std::any_of(buttons.begin(), buttons.end(), [](const QToolButton* button) { return button->isVisible(); });
    };
    Check(!offers_more(), "a mão não oferece o que não tem");
    bar.Pick(ToolId::Move);
    Check(offers_more(), "o Mover oferece os passos do painel");
}

void TestOpensPanel(const Bar& bar) {
    std::cout << "[7] O botão abre as opções no painel" << std::endl;
    bar.Pick(ToolId::Bucket);
    for (QToolButton* button : bar.Options().findChildren<QToolButton*>("toolOptionsMore")) {
        if (button->isVisible()) {
            button->click();
        }
    }
    Check(DrawTest::WaitFor([&bar]() { return bar.shell.IsOpen(ZoneId::Left2); }, 5000), "a gaveta com o Básico abre");
}

void TestNarrow(const Bar& bar) {
    std::cout << "[8] Janela estreita: o que não cabe vai para o », e o » não oferece o que não serve" << std::endl;
    bar.window.resize(1024, 700);
    for (const ToolId tool : {ToolId::SelectWand, ToolId::Brush, ToolId::Bucket}) {
        bar.Pick(tool);
        for (const QString& id : bar.shell.Frame(bar.zone).OverflowPieces()) {
            Check(PieceFitsTool(id, tool), "no »: " + id);
        }
    }
    bar.window.resize(1600, 900);
    Bar::Settle();
}

void TestOldCopies() {
    std::cout << "[9] Cópia de antes ganha as opções da ferramenta; a arrumada fica como está" << std::endl;
    for (const auto& [key, zone] : {std::pair("estudio", ZoneId::Top1), {"essencial", ZoneId::Top2}, {"imersivo", ZoneId::Top1}}) {
        InterfaceSpec old = *FindFactory(key);
        for (const char* newer : {"ferr", "novo", "tema", "esp3", "press", "simet", "guia"}) {
            old.At(zone).pieces.removeAll(QLatin1String(newer));
        }
        const auto read = [&old](int revision) {
            QJsonObject root = QJsonDocument::fromJson(ToJson(old)).object();
            root["revisao"] = revision;
            return *FromJson(QJsonDocument(root).toJson());
        };
        Check(read(3).At(zone).pieces == FindFactory(key)->At(zone).pieces, QString("%1: ganha").arg(key));
        Check(!read(4).At(zone).pieces.contains("ferr"), QString("%1: quem a tirou não a ganha de volta").arg(key));
    }
}

void TakeShots(const Bar& bar) {
    if (qEnvironmentVariableIsEmpty("DRAW_TEST_SHOTS")) {
        return;
    }
    for (const ThemeSpec& theme : {ThemePresets::DrawDark(), ThemePresets::DrawLight()}) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
        const QString look = QColor(theme.colors.surface.window).lightness() < 128 ? "escuro" : "claro";
        for (const int width : {1366, 1920}) {
            bar.window.resize(width, 768);
            for (const ToolId tool : {ToolId::Brush, ToolId::SelectRect, ToolId::SelectWand, ToolId::Bucket, ToolId::Gradient,
                                      ToolId::Move, ToolId::Ruler, ToolId::Liquify, ToolId::Shape, ToolId::LineworkPen}) {
                bar.Pick(tool);
                bar.Shot(QString("%1_%2_%3_%4").arg(bar.zone == ZoneId::Top1 ? "estudio" : "essencial", look)
                             .arg(width).arg(static_cast<int>(tool), 2, 10, QChar('0')));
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
    TestOldCopies();
    StartMain window;
    LiveShell* shell = InstallInterface(window, "essencial");
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();
    Check(shell != nullptr, "a interface foi montada");
    if (shell) {
        const Bar bar{window, *shell, *window.GetToolPanelWidget(), ZoneId::Top2};
        TestWhatShows(bar);
        TestSiblings(bar);
        TestMirrors(bar);
        TestQuietCombos(bar);
        TestLinework(bar);
        TestMore(bar);
        TestNarrow(bar);
        TestOpensPanel(bar);
        TakeShots(bar);
        shell->SetSpec(*FindFactory("estudio"));
        const Bar studio{window, *shell, *window.GetToolPanelWidget(), ZoneId::Top1};
        window.resize(1366, 768);   // tela de notebook: o desfazer não pode sumir ao trocar de ferramenta
        TestWhatShows(studio);
        TakeShots(studio);
    }
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
