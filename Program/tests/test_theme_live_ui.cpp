// Trocar de tema com o DRAW aberto tem de dar a mesma tela que abrir já nele, pixel a pixel, na janela de
// sempre e nas interfaces por zonas, ida e volta. O que se pinta uma vez só aparece aqui como diferença.
// E a leitura: os textos dos temas prontos têm contraste, e os ícones se veem no claro.
#include "../src/ui/brush/brush_cell_widget.hpp"
#include "../src/ui/brush/brush_icon_factory.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/common/ui_icons.hpp"
#include "../src/ui/dialogs/about_dialog.hpp"
#include "../src/ui/dialogs/new_canvas_dialog.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/preferences/theme_editor_page.hpp"
#include "../src/ui/preferences/theme_preview_session.hpp"
#include "../src/ui/theme/live_theme.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QMenu>
#include <QMenuBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr QSize kWindow(1500, 950);
constexpr int kSettleMs = 400;
constexpr int kStrokesMs = 5000;
constexpr int kPaintMs = 200;
constexpr double kReadable = 4.5;       // WCAG AA para texto pequeno
constexpr double kVisibleIcon = 3.0;    // WCAG para desenho
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

void Shot(const QImage& image, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        image.save(QDir(folder).filePath(QStringLiteral("tema_%1.png").arg(name)));
    }
}

std::unique_ptr<StartMain> OpenWindow(const QString& interface) {
    auto window = std::make_unique<StartMain>();
    window->resize(kWindow);
    Zones::InstallInterface(*window, interface);
    window->show();
    DrawTest::PumpEventsFor(kSettleMs);
    return window;
}

// Na gaveta de pincéis o traço de cada um chega aos poucos, depois de a janela aparecer.
bool StrokesReady(const QWidget& window) {
    const auto cells = window.findChildren<BrushCellWidget*>();
    return std::none_of(cells.begin(), cells.end(), [](const BrushCellWidget* cell) {
        return cell->WantsStroke() && !cell->visibleRegion().isEmpty();
    });
}

QImage Picture(QWidget& window) {
    DrawTest::PumpEventsFor(kPaintMs);
    Check(DrawTest::WaitFor([&window]() { return StrokesReady(window); }, kStrokesMs), "os traços dos pincéis ficam prontos");
    return window.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

// A área que mudou, para a mensagem dizer onde olhar.
QRect Difference(const QImage& a, const QImage& b) {
    if (a.size() != b.size()) {
        return a.rect().united(b.rect());
    }
    QRect area;
    for (int y = 0; y < a.height(); ++y) {
        const auto* line_a = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* line_b = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            if (line_a[x] != line_b[x]) {
                area = area.united(QRect(x, y, 1, 1));
            }
        }
    }
    return area;
}

void SwitchTo(const ThemeSpec& theme) {
    Theme::SetActive(theme);
    Theme::ApplyToOpenApplication();
}

void TestSwitchEqualsReopen(const QString& interface) {
    const QString where = interface.isEmpty() ? QStringLiteral("janela de sempre") : interface;
    std::cout << "[1] " << where.toStdString() << std::endl;
    // Só cores: os tamanhos têm um aviso próprio na página do tema.
    ThemeSpec dark = ThemePresets::DrawDark();
    const ThemeSpec light = ThemePresets::DrawLight();
    Theme::SetActive(light);
    const QImage born_light = Picture(*OpenWindow(interface));
    Theme::SetActive(dark);
    auto window = OpenWindow(interface);
    const QImage born_dark = Picture(*window);
    Shot(born_dark, where + "_escuro");
    Shot(born_light, where + "_claro");
    SwitchTo(light);
    const QImage switched = Picture(*window);
    const QRect late = Difference(switched, born_light);
    if (!late.isEmpty()) {
        Shot(switched, where + "_trocado");
    }
    Check(late.isEmpty(), QString("%1: escuro -> claro deixou diferente a área %2,%3 %4x%5")
                              .arg(where).arg(late.x()).arg(late.y()).arg(late.width()).arg(late.height()));
    SwitchTo(dark);
    const QRect back = Difference(Picture(*window), born_dark);
    Check(back.isEmpty(), QString("%1: a volta para o escuro deixou diferente a área %2,%3 %4x%5")
                              .arg(where).arg(back.x()).arg(back.y()).arg(back.width()).arg(back.height()));
}

// Sem conferência automática: as telas saem em imagem para se olhar (DRAW_TEST_SHOTS).
void ShootDialogs() {
    if (!qEnvironmentVariableIsSet("DRAW_TEST_SHOTS")) {
        return;
    }
    for (const ThemePresets::Entry& preset : {ThemePresets::All()[0], ThemePresets::All()[1]}) {
        const QString name = QString(preset.name).section(' ', -1);
        SwitchTo(preset.build());
        auto window = OpenWindow("classico");
        PreferencesDialog preferences(*window);
        NewCanvasDialog new_canvas(window.get());
        AboutDialog about(AboutDialog::DialogType::Program, window.get());
        for (QDialog* dialog : {static_cast<QDialog*>(&preferences), static_cast<QDialog*>(&new_canvas),
                                static_cast<QDialog*>(&about)}) {
            dialog->show();
            Shot(Picture(*dialog), QString("%1_%2").arg(dialog->metaObject()->className(), name).replace("::", "_"));
            for (QTabWidget* tabs : dialog->findChildren<QTabWidget*>()) {
                for (int page = 0; page < tabs->count(); ++page) {
                    tabs->setCurrentIndex(page);
                    Shot(Picture(*dialog), QString("%1_%2_aba%3").arg(dialog->metaObject()->className(), name).arg(page).replace("::", "_"));
                }
            }
            dialog->close();
        }
        for (QAction* top : window->menuBar()->actions()) {
            if (top->text().contains("ajuda", Qt::CaseInsensitive) && top->menu()) {
                top->menu()->setActiveAction(top->menu()->actions().value(0));
                Shot(Picture(*top->menu()), "menu_" + name);
            }
        }
    }
}

constexpr float kZoomOut = 0.3F;   // sobra fundo em volta da folha

QVector<QImage> PictureEveryTool(StartMain& window) {
    QVector<QImage> pictures;
    for (const ToolId tool : {ToolId::Bucket, ToolId::Gradient, ToolId::Crop, ToolId::Eyedropper, ToolId::SelectWand,
                              ToolId::Move, ToolId::Hand, ToolId::Ruler, ToolId::Liquify, ToolId::Shape,
                              ToolId::LineworkPen, ToolId::Eraser}) {
        window.GetToolPanelWidget()->SelectTool(tool);
        window.GetCanvasWidget()->SetZoom(kZoomOut);
        pictures.append(Picture(window));
    }
    return pictures;
}

void TestEveryToolPanel() {
    std::cout << "[5] O painel de cada ferramenta, e o fundo em volta da folha" << std::endl;
    Theme::SetActive(ThemePresets::DrawLight());
    // Uma volta antes, noutra janela: ela muda o que o programa lembra ao fechar (suavização, último pincel).
    PictureEveryTool(*OpenWindow(QString()));
    auto reference = OpenWindow(QString());
    PictureEveryTool(*reference);   // e cada categoria volta à última ferramenta usada
    const QVector<QImage> born_light = PictureEveryTool(*reference);
    reference.reset();
    Theme::SetActive(ThemePresets::DrawDark());
    auto window = OpenWindow(QString());
    PictureEveryTool(*window);   // os painéis nascem no escuro
    SwitchTo(ThemePresets::DrawLight());
    const QVector<QImage> switched = PictureEveryTool(*window);
    for (int i = 0; i < born_light.size(); ++i) {
        const QRect late = Difference(switched[i], born_light[i]);
        Shot(born_light[i], QString("ferramenta_%1").arg(i));
        if (!late.isEmpty()) {
            Shot(switched[i], QString("ferramenta_%1_trocada").arg(i));
        }
        Check(late.isEmpty(), QString("ferramenta %1: diferente em %2,%3 %4x%5")
                                  .arg(i).arg(late.x()).arg(late.y()).arg(late.width()).arg(late.height()));
    }
}

double Luminance(const QColor& color) {
    const auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

double Contrast(const QColor& a, const QColor& b) {
    const double one = Luminance(a);
    const double two = Luminance(b);
    return (std::max(one, two) + 0.05) / (std::min(one, two) + 0.05);
}

void TestReadable() {
    std::cout << "[2] Textos legíveis nos temas novos" << std::endl;
    for (ThemeSpec (*build)() : {&ThemePresets::DrawDark, &ThemePresets::DrawLight}) {
        const ThemePalette c = build().colors;
        const std::pair<QString, QString> pairs[] = {
            {LiveTheme::TextOnSoftFill(build()), c.brand.primary_menu_selected}, {LiveTheme::TextOnSoftFill(build()), c.semantic.raster_active_bg},
            {LiveTheme::TextOnSoftFill(build()), c.surface.control_hover}, {LiveTheme::TextOnSoftFill(build()), c.surface.panel},
            {c.text.primary, c.surface.window},      {c.text.primary, c.surface.control},
            {c.text.primary, c.surface.deep},        {c.text.secondary, c.surface.window},
            {c.text.muted, c.surface.window},        {c.text.menu_bar, c.surface.window},
            {c.brand.primary_soft_text, c.brand.primary_soft_bg}, {c.text.on_accent, c.brand.primary_action},
            {c.text.on_accent, c.semantic.success_hover},         {c.semantic.accent_info, c.surface.window},
            {c.semantic.accent_info, c.semantic.raster_active_bg}, {c.semantic.danger, c.surface.window},
            {c.brand.secondary_text, c.brand.secondary_soft_bg},  {c.text.on_accent, c.semantic.confirm},
        };
        for (const auto& [ink, paper] : pairs) {
            const double contrast = Contrast(QColor(ink), QColor(paper));
            Check(contrast >= kReadable, QString("%1 sobre %2 só tem contraste %3").arg(ink, paper).arg(contrast));
        }
        ThemeSpec read;
        Check(ThemeStorage::Parse(ThemeStorage::Serialize(build()), read).ok && SameTheme(read, build()),
              "o tema grava e volta igual");
    }
}

double StrongestContrast(const QIcon& icon, const QColor& paper) {
    const QImage image = icon.pixmap(QSize(24, 24)).toImage().convertToFormat(QImage::Format_ARGB32);
    double strongest = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            strongest = color.alphaF() > 0.8F ? std::max(strongest, Contrast(color, paper)) : strongest;
        }
    }
    return strongest;
}

void TestIcons() {
    std::cout << "[3] Um ícone já posto muda com o tema, e se vê nos dois" << std::endl;
    const QIcon icons[] = {UiIcons::Trash(), UiIcons::Detach(), UiIcons::NewLayer(), UiIcons::ArrowUp(), UiIcons::Swap(),
                           UiIcons::Triangle(Qt::UpArrow), UiIcons::Eye(true), UiIcons::NewFolder(),
                           BrushIconFactory::GetIcon(ToolId::Hand), BrushIconFactory::GetIcon(ToolId::Bucket)};
    for (ThemeSpec (*build)() : {&ThemePresets::DrawDark, &ThemePresets::DrawLight, &ThemePresets::DrawDark}) {
        Theme::SetActive(build());
        int index = 0;
        for (const QIcon& icon : icons) {
            const double contrast = StrongestContrast(icon, QColor(Theme::Active().colors.surface.window));
            Check(contrast >= kVisibleIcon, QString("ícone %1 apagado (%2)").arg(index).arg(contrast));
            ++index;
        }
    }
}

void TestChooser() {
    std::cout << "[4] A lista de prontos na página do tema" << std::endl;
    ThemeEditorPage page(ThemePresets::SoftGraphite());
    auto* list = page.findChild<QComboBox*>("themePresets");
    Check(list && list->count() == 3 && list->currentText() == "Soft Graphite", "mostra qual está em uso");
    ThemeSpec asked;
    QObject::connect(&page, &ThemeEditorPage::specChanged, &page, [&](const ThemeSpec& spec) { asked = spec; });
    emit list->activated(1);
    Check(SameTheme(asked, ThemePresets::DrawLight()), "escolher aplica na hora");
    Check(list->currentIndex() == 1, "e fica escolhido");
    Check(page.SetFieldText("colors.brand.primary", "#112233"), "mexer numa cor");
    Check(list->currentIndex() == -1, "deixa de ser um dos prontos");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    qunsetenv(Zones::kInterfaceEnvVar);
    QApplication app(argc, argv);
    InstallAppAppearance();
    TestReadable();
    TestIcons();
    TestChooser();
    for (const char* interface : {"", "classico", "estudio", "essencial"}) {
        TestSwitchEqualsReopen(QLatin1String(interface));
    }
    TestEveryToolPanel();
    ShootDialogs();
    if (g_failures > 0) {
        std::cerr << "ThemeLiveUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "ThemeLiveUi: todos os testes passaram." << std::endl;
    return 0;
}
