// F67 — o Criador de interface: montar arrastando, as cinco abas, a Conferência, os temas, testar,
// usar e os arquivos. Mexe no DRAW de verdade que ele monta por dentro.
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/creator/creator_inspector.hpp"
#include "../src/ui/creator/creator_tabs.hpp"
#include "../src/ui/creator/creator_window.hpp"
#include "../src/ui/creator/edit_overlay.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/qt_bridge/qt_raster_codec.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "../src/ui/interface/theme_shades.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDropEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <iostream>

using namespace Draw::Creator;
using namespace Draw::Zones;

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool ok, const QString& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

void Settle(int ms = 30) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void Shot(CreatorWindow& window, const QString& folder, const QString& name) {
    Settle(folder.isEmpty() ? 30 : 320);   // a foto do DRAW assenta em ~260 ms
    if (!folder.isEmpty()) {
        window.grab().save(QDir(folder).filePath("criador_" + name + ".png"));
    }
}

void Click(QWidget& target, const QPoint& pos) {
    QMouseEvent press(QEvent::MouseButtonPress, pos, target.mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&target, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, target.mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&target, &release);
}

// Os mesmos eventos que o sistema manda num arrasto de verdade.
void DropPiece(EditOverlay& overlay, const QString& id, const QPoint& pos, const std::function<void()>& before = {}) {
    QMimeData data;
    data.setData(kPieceMime, id.toUtf8());
    QDragEnterEvent enter(pos, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &enter);
    QDragMoveEvent move(pos, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &move);
    if (before) {
        before();
    }
    QDropEvent drop(pos, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &drop);
    Settle();
}

void TestDragging(CreatorWindow& window, const QString& folder) {
    Model& model = window.Editing();
    EditOverlay& overlay = window.Overlay();
    LiveShell& shell = window.Shell();
    model.Open(*FindFactory("essencial"));
    Settle();
    Shot(window, folder, "1_essencial");
    // Clicar numa peça da tela escolhe a peça.
    const int layers = static_cast<int>(model.Spec().At(ZoneId::Right1).pieces.indexOf("camadas"));
    Click(overlay, overlay.ToView(shell.PieceRect(ZoneId::Right1, layers).center()));
    Check(model.Piece() == "camadas" && model.Zone() == ZoneId::Right1, "clicar na tela escolhe a peça");
    Shot(window, folder, "2_peca_escolhida");
    // Leva o histórico para o começo da coluna da direita.
    DropPiece(overlay, "hist", overlay.ToView(shell.ZoneRect(ZoneId::Right1).topLeft() + QPoint(20, 8)));
    Check(model.Spec().At(ZoneId::Right1).pieces.first() == "hist", "solta no alto da coluna: vira a primeira");
    Check(!model.Spec().At(ZoneId::Right2).pieces.contains("hist"), "e sai da coluna de antes");
    Check(!model.Spec().IsFactory() && model.Spec().name == "Meu Essencial", "mexer numa de fábrica faz uma cópia");
    model.Undo();
    Check(model.Spec().IsFactory() && model.Spec() == *FindFactory("essencial"), "desfazer devolve a de fábrica");
    model.Redo();
    // Zona desligada: aparece tracejada durante o arrasto e liga ao receber.
    Check(!model.Spec().At(ZoneId::Bottom).on, "a base começa desligada");
    DropPiece(overlay, "status", overlay.ToView(overlay.SlotRect(ZoneId::Bottom).center()),
              [&]() { Shot(window, folder, "3_arrastando"); });
    Check(model.Spec().At(ZoneId::Bottom).on && model.Spec().At(ZoneId::Bottom).pieces == QStringList("status"),
          "soltar na zona tracejada liga a zona");
    Shot(window, folder, "4_montada");
    // Soltar no desenho não faz nada.
    const InterfaceSpec before = model.Spec();
    DropPiece(overlay, "tools", overlay.ToView(shell.CenterRect().center()));
    Check(model.Spec() == before, "soltar no meio do desenho não muda nada");
}

void TestTabs(CreatorWindow& window, const QString& folder) {
    Model& model = window.Editing();
    auto* tabs = window.findChild<CreatorTabs*>("creatorTabs");
    const char* names[] = {"estrutura", "pecas", "acao", "cor", "medidas"};
    for (int i = 0; i < tabs->count(); ++i) {
        tabs->setCurrentIndex(i);
        Shot(window, folder, QString("5_aba_%1").arg(names[i]));
    }
    Check(tabs->count() == 5, "cinco abas");
    tabs->setCurrentIndex(0);
    // Um arrasto de barra é um passo só.
    model.SelectZone(ZoneId::Right1);
    Settle();
    auto* slider = window.findChild<QWidget*>("creatorInspector")->findChild<QSlider*>("valueSlider");
    const int width_before = window.Shell().ZoneRect(ZoneId::Right1).width();
    const int size_before = model.Spec().At(ZoneId::Right1).size;
    emit slider->sliderPressed();
    for (int step = 1; step <= 5; ++step) {
        slider->setValue(size_before + 10 * step);
    }
    emit slider->sliderReleased();
    Settle();
    Check(window.Shell().ZoneRect(ZoneId::Right1).width() == width_before + 50, "a barra de largura alarga a coluna de verdade");
    model.Undo();
    Check(model.Spec().At(ZoneId::Right1).size == size_before, "o arrasto inteiro sai num desfazer");
}

void TestFindings(CreatorWindow& window) {
    Model& model = window.Editing();
    model.Open(*FindFactory("essencial"));
    Settle();
    const auto problems = [&]() {
        const auto all = Inspect(model, window.Shell());
        return std::count_if(all.begin(), all.end(), [](const Finding& f) { return f.level == Finding::Level::Problem; });
    };
    for (const InterfaceSpec& spec : FactoryInterfaces()) {
        model.Open(spec);
        Settle();
        for (const Finding& f : Inspect(model, window.Shell())) {
            std::cout << "  [" << spec.name.toStdString() << "] " << f.text.toStdString() << std::endl;
        }
        Check(problems() == 0, "de fábrica sem problema: " + spec.name);
    }
    model.Open(*FindFactory("essencial"));
    model.RemovePiece("tools");
    model.RemovePiece("menu");
    Settle();
    Check(problems() == 2, "sem menu e sem ferramentas: dois problemas");
    // O botão de consertar da própria tela, até acabar.
    for (int guard = 0; guard < 8 && problems() > 0; ++guard) {
        QPushButton* fix = nullptr;
        for (QPushButton* button : window.findChild<QWidget*>("creatorInspector")->findChildren<QPushButton*>("fixFinding")) {
            fix = !fix && button->isVisible() ? button : fix;
        }
        if (!fix) {
            break;
        }
        fix->click();
        Settle();
    }
    Check(problems() == 0, "os botões da conferência consertam");
}

// As listas se pintam fora da folha de estilos da janela: ficavam escuras num tema claro.
void CheckListsFollow(CreatorWindow& window, const ThemePreset& preset) {
    for (const ZoneId id : {ZoneId::Left2, ZoneId::Right1}) {
        const QImage zone = const_cast<ZoneFrame&>(window.Shell().Frame(id)).grab().toImage();
        int same = 0;
        int all = 0;
        for (int y = 0; y < zone.height(); y += 4) {
            for (int x = 0; x < zone.width(); x += 4) {
                same += (zone.pixelColor(x, y).lightnessF() > 0.5) == preset.light;
                ++all;
            }
        }
        Check(same > all * 3 / 4, QString("tema %1: %2 acompanha (%3%)").arg(preset.name, ZoneName(id)).arg(100 * same / std::max(1, all)));
    }
}

void TestThemes(CreatorWindow& window, const QString& folder) {
    Model& model = window.Editing();
    model.Open(*FindFactory("essencial"));
    for (const ThemePreset& preset : ThemePresetList()) {
        model.Edit([&](InterfaceSpec& s) { s.theme.preset = preset.key; });
        const auto weak = FindWeakText(BuildTheme(model.Spec().theme));
        Check(weak.empty(), QString("tema %1 legível%2").arg(preset.name, weak.empty() ? "" : ": " + weak.front().where));
        Shot(window, folder, QString("6_tema_%1").arg(preset.key));
        CheckListsFollow(window, preset);
    }
    model.Edit([](InterfaceSpec& s) {
        s.theme.preset = "escuro";
        s.theme.accent = "#C2410C";
        s.theme.radius_percent = 200;
        s.theme.font_percent = 125;
    });
    ThemeChoice yellow = model.Spec().theme;
    yellow.accent = "#FFD400";
    Check(FindWeakText(BuildTheme(yellow)).empty(), "destaque amarelo no tema escuro continua legível");
    const Draw::ThemeSpec theme = BuildTheme(model.Spec().theme);
    Check(theme.metrics.typography.base_font_px > Draw::ThemePresets::SoftGraphite().metrics.typography.base_font_px,
          "letras maiores chegam ao tema");
    Check(Draw::Theme::Active().colors.brand.primary_action == theme.colors.brand.primary_action, "o DRAW recebe o destaque");
    Shot(window, folder, "7_cor_propria");
}

void TestTestingAndUse(CreatorWindow& window, const QString& folder) {
    Model& model = window.Editing();
    LiveShell& shell = window.Shell();
    model.Open(*FindFactory("imersivo"));
    Settle();
    Check(shell.Frame(ZoneId::Left1).isVisible(), "editando, a zona escondida aparece");
    window.SetTesting(true);
    Settle(80);
    Check(!shell.Frame(ZoneId::Left1).isVisible() && !window.Overlay().isVisible(), "testando, ela vai para a borda");
    const QRect center = shell.CenterRect();
    shell.PointerAt(QPoint(center.right() - 4, center.center().y()), false);
    Settle(400);
    Check(shell.IsOpen(ZoneId::Right1), "chegar na borda abre no teste");
    Shot(window, folder, "8_testando_imersivo");
    window.SetTesting(false);
    Settle();

    // Usar e não responder: volta a de antes. Aqui a resposta é "voltar", o mesmo fim da contagem.
    model.Open(*FindFactory("essencial"));
    window.Use();
    Settle();
    Check(window.SecondsLeft() == kConfirmSeconds, "a contagem começa em 15");
    Shot(window, folder, "9_manter");
    window.FinishUse(true);
    model.Open(*FindFactory("classico"));
    window.Use();
    window.FinishUse(false);
    Check(model.Spec().factory_key.isEmpty() || model.Spec().factory_key == "essencial", "sem confirmar, volta a de antes");
    Check(ChosenInterface() == "essencial", "a que ficou em uso é a que o DRAW vai abrir");
    model.Open(*FindFactory("imersivo"));
    model.RemovePiece("menu");
    model.RemovePiece("menub");
    window.Use();
    Check(window.SecondsLeft() == 0 && ChosenInterface() == "essencial", "sem menu não dá para usar");
    model.Open(*FindFactory("imersivo"));
    window.Rescue();
    Check(model.Spec().factory_key == "classico" && !window.IsTesting(), "o resgate volta ao Clássico");
    Shot(window, folder, "10_classico");
}

// O tema na tela do Criador é o da interface em edição: o botão da amostra não pode gravar o da pessoa.
void TestThemeButtonIsOnlyASample(CreatorWindow& window) {
    Draw::ThemeSpec mine = Draw::ThemePresets::SoftGraphite();
    mine.colors.brand.primary = "#AA3377";
    const QString file = Draw::ThemeStorage::DefaultFilePath();
    Check(Draw::ThemeStorage::SaveToFile(file, mine), "a pessoa tem um tema dela");
    const QStringList before = QFileInfo(file).dir().entryList(QDir::Files);
    window.Editing().Open(*FindFactory("essencial"));
    window.SetTesting(true);
    Settle();
    QToolButton* button = nullptr;
    for (const ZoneFrame::ShownPiece& piece : window.Shell().Frame(ZoneId::Top1).Pieces()) {
        button = piece.id == "tema" ? qobject_cast<QToolButton*>(piece.widget) : button;
    }
    Check(button, "a amostra tem o botão de tema");
    if (button) {
        button->click();
        Settle();
    }
    Draw::ThemeSpec kept;
    Check(Draw::ThemeStorage::LoadFromFile(file, kept).ok && Draw::SameTheme(kept, mine), "o tema dela continua igual");
    Check(QFileInfo(file).dir().entryList(QDir::Files) == before, "e nada mais foi gravado ao lado");
    window.SetTesting(false);
    Settle();
}

void TestFiles(CreatorWindow& window) {
    Model& model = window.Editing();
    model.Open(*FindFactory("estudio"));
    Check(window.SaveAs("Conferência do teste"), "salva");
    const auto gallery = window.findChildren<QToolButton*>("galleryItem");
    Check(std::any_of(gallery.begin(), gallery.end(), [](auto* b) { return b->text() == "Conferência do teste"; }),
          "a salva aparece na galeria");
    const auto loaded = LoadInterface(PathFor("Conferência do teste"));
    Check(loaded && loaded->SameDesign(model.Spec()), "e volta igual do disco");
    Check(PathFor("x").contains("/DRAW/interface/"), "na pasta interface do DRAW");
    window.Use();
    window.FinishUse(true);
    Check(ChosenInterface() == PathFor("Conferência do teste"), "a sua também pode ficar em uso");
    model.Open(*FindFactory("essencial"));
    model.Edit([](InterfaceSpec& s) { s.tool_names = !s.tool_names; });
    Check(window.SaveAs(model.Spec().name), "salva a cópia");
    const QString first = model.Spec().name;
    model.Open(*FindFactory("essencial"));
    model.Edit([](InterfaceSpec& s) { s.tool_names = !s.tool_names; });
    Check(model.Spec().name != first, "cópia nova não cai por cima da salva");
    QFile::remove(PathFor(first));
    Check(RememberInterface(QString()), "limpa a escolha do teste");
    QFile::remove(PathFor("Conferência do teste"));
}

// A de um amigo com o mesmo nome da minha: importar e salvar guarda as duas.
void TestImport(CreatorWindow& window) {
    Model& model = window.Editing();
    InterfaceSpec mine = *FindFactory("estudio");
    mine.factory_key.clear();
    mine.name = "Do amigo";
    InterfaceSpec other = *FindFactory("imersivo");
    other.factory_key.clear();
    other.name = mine.name;
    QTemporaryDir downloads;
    const QString file = downloads.filePath("chegou.interface");
    Check(SaveInterface(PathFor(mine.name), mine) && SaveInterface(file, other), "grava a minha e a que chegou");
    window.ImportFrom(file);
    Check(model.Spec().name == "Do amigo 2" && model.Spec().SameLayout(other), "a que chega ganha outro nome");
    Check(window.SaveAs(model.Spec().name), "salva a que chegou");
    const auto kept = LoadInterface(PathFor(mine.name));
    Check(kept && kept->SameDesign(mine), "a minha continua igual");
    const QString back = downloads.filePath("minha.interface");
    Check(SaveInterface(back, mine), "exporta a minha");
    window.ImportFrom(back);
    Check(model.Spec().name == mine.name, "importar a mesma de volta não faz cópia");
    QFile::remove(PathFor(mine.name));
    QFile::remove(PathFor("Do amigo 2"));
}

// O que o DRAW aberto fica sabendo, e o aviso de trabalho não salvo.
void TestTellsDraw(CreatorWindow& window) {
    Model& model = window.Editing();
    QStringList used;
    QStringList saved;
    QObject::connect(&window, &CreatorWindow::used, &window, [&used](const QString& request) { used << request; });
    QObject::connect(&window, &CreatorWindow::saved, &window, [&saved](const QString& path) { saved << path; });
    model.Open(*FindFactory("estudio"));
    Check(!window.HasUnsavedWork(), "de fábrica não há o que salvar");
    model.Edit([](InterfaceSpec& s) { s.tool_names = !s.tool_names; });
    Check(window.HasUnsavedWork(), "mexeu: falta salvar");
    Check(window.SaveAs("Aviso") && saved == QStringList(PathFor("Aviso")), "salvar avisa qual");
    Check(!window.HasUnsavedWork(), "salva: nada pendente");
    window.Use();
    window.FinishUse(false);
    Check(used.isEmpty(), "sem confirmar, o DRAW não troca");
    model.Open(*LoadInterface(PathFor("Aviso")));
    window.Use();
    window.FinishUse(true);
    Check(used == QStringList(PathFor("Aviso")), "confirmar avisa o DRAW");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    Draw::InstallAppAppearance();
    Draw::RegisterQtRasterCodec();   // o desenho de exemplo é um PNG
    SetInterfacesFolder(temp_home.filePath("DRAW/interface"));
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    {
        CreatorWindow window;
        window.resize(1600, 900);
        window.show();
        Settle(150);
        Shot(window, folder, "0_como_abriu");
        Check(!window.Editing().CanUndo(), "ao abrir não há o que desfazer");
        TestDragging(window, folder);
        TestTabs(window, folder);
        TestFindings(window);
        TestThemes(window, folder);
        TestTestingAndUse(window, folder);
        TestThemeButtonIsOnlyASample(window);
        TestFiles(window);
        TestImport(window);
        TestTellsDraw(window);
    }
    std::cout << g_checks << " conferências, " << g_failures << " falha(s)" << std::endl;
    return g_failures == 0 ? 0 : 1;
}
