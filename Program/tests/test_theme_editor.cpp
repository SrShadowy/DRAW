// F16 — editor de tema (Preferencias -> Tema): pagina gerada do esquema do .theme, validacao
// estrita a cada edicao, importar/exportar, busca, e a pre-visualizacao ao vivo com reversao.
// O OK do dialogo grava no draw.theme ao lado do executavel (o do usuario): aqui o Commit e testado
// pela sessao num caminho temporario, e o dialogo real so pelo Cancelar (que nao pode gravar nada).
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "../src/ui/preferences/theme_editor_page.hpp"
#include "../src/ui/preferences/theme_preview_session.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kTestWindowWidth = 720;
constexpr int kTestWindowHeight = 620;
constexpr int kPreferencesTabs = 8;   // Geral, Tela inicial, Interface, Tema, Painéis, Atalhos, Caneta e teclas, Desempenho

int CountLeaves(const QJsonObject& object) {
    int count = 0;
    for (auto it = object.begin(); it != object.end(); ++it) {
        count += it.value().isObject() ? CountLeaves(it.value().toObject()) : 1;
    }
    return count;
}

QByteArray ReadFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

// Teste 1 — todo campo do esquema tem editor, com o tipo certo (double vem do codec, nao do valor).
void TestPageCoversSchema() {
    std::cout << "[1] pagina cobre todo o esquema com o editor certo..." << std::endl;
    const ThemeSpec spec = ThemePresets::SoftGraphite();
    ThemeEditorPage page(spec);
    const QJsonObject root = QJsonDocument::fromJson(ThemeStorage::Serialize(spec)).object();
    const QJsonObject colors = root.value("colors").toObject();
    const QJsonObject metrics = root.value("metrics").toObject();
    const int leaves = CountLeaves(colors) + CountLeaves(metrics);
    assert(leaves > 0);
    assert(static_cast<int>(page.findChildren<QWidget*>().size()) > leaves);

    for (const QString& section : {QStringLiteral("colors"), QStringLiteral("metrics")}) {
        const QJsonObject groups = root.value(section).toObject();
        for (auto g = groups.begin(); g != groups.end(); ++g) {
            const QJsonObject fields = g.value().toObject();
            for (auto f = fields.begin(); f != fields.end(); ++f) {
                const QString path = section + "." + g.key() + "." + f.key();
                assert(page.EditorFor(path) != nullptr);
            }
        }
    }
    // compact_line_height vale 1 no JSON mas e double no C++: precisa de spin decimal.
    assert(qobject_cast<QDoubleSpinBox*>(page.EditorFor("metrics.typography.compact_line_height")));
    assert(qobject_cast<QDoubleSpinBox*>(page.EditorFor("metrics.shape.border_active_px")));
    assert(qobject_cast<QSpinBox*>(page.EditorFor("metrics.shape.radius_md_px")));
    QWidget* color = page.EditorFor("colors.surface.window");
    assert(color && color->findChild<QToolButton*>() && color->findChild<QLineEdit*>());
    QWidget* font = page.EditorFor("metrics.typography.ui_font_family");
    assert(font && font->findChild<QLineEdit*>() && !font->findChild<QToolButton*>());
}

// Teste 2 — edicao valida vira specChanged; invalida mostra erro e nao muda nada.
void TestEditsAreValidated() {
    std::cout << "[2] edicao valida aplica; invalida e recusada com mensagem..." << std::endl;
    ThemeEditorPage page(ThemePresets::SoftGraphite());
    int emitted = 0;
    QObject::connect(&page, &ThemeEditorPage::specChanged, [&emitted](const ThemeSpec&) { ++emitted; });

    assert(page.SetFieldText("colors.surface.window", "#123456"));
    assert(page.Current().colors.surface.window == "#123456");
    assert(page.SetFieldText("metrics.shape.radius_md_px", "9"));
    assert(page.Current().metrics.shape.radius_md_px == 9);
    assert(page.SetFieldText("metrics.typography.compact_line_height", "1.25"));
    assert(page.Current().metrics.typography.compact_line_height == 1.25);
    assert(emitted == 3);

    const ThemeSpec before = page.Current();
    assert(!page.SetFieldText("colors.surface.window", "nao-e-cor"));
    assert(!page.LastError().isEmpty());
    assert(SameTheme(page.Current(), before));
    // O campo recusado volta ao ultimo valor valido.
    assert(page.EditorFor("colors.surface.window")->findChild<QLineEdit*>()->text() == "#123456");
    // Dentro da faixa do spin (<= 512) mas fora da do esquema (fonte <= 72): o Parse recusa.
    assert(!page.SetFieldText("metrics.typography.title_font_px", "200"));
    assert(SameTheme(page.Current(), before));
    assert(qobject_cast<QSpinBox*>(page.EditorFor("metrics.typography.title_font_px"))->value() ==
           before.metrics.typography.title_font_px);
    assert(emitted == 3);

    assert(page.SetFieldText("colors.surface.window", "rgba(10, 20, 30, 128)"));
    assert(page.Current().colors.surface.window == "rgba(10, 20, 30, 128)");
    assert(page.LastError().isEmpty());
}

// Teste 3 — exportar e importar ida e volta; arquivo invalido nao muda o tema.
void TestImportExport() {
    std::cout << "[3] exportar/importar ida e volta; arquivo invalido recusado..." << std::endl;
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const QString exported = tmp.filePath("meu.theme");

    ThemeEditorPage page(ThemePresets::SoftGraphite());
    assert(page.SetFieldText("colors.brand.primary", "#ff8800"));
    const ThemeSpec saved = page.Current();
    assert(page.ExportTo(exported));

    page.SetSpec(ThemePresets::SoftGraphite());
    assert(!SameTheme(page.Current(), saved));
    assert(page.ImportFrom(exported));
    assert(SameTheme(page.Current(), saved));
    assert(qobject_cast<QLineEdit*>(page.EditorFor("colors.brand.primary")->findChild<QLineEdit*>())
               ->text() == "#ff8800");

    const QString broken = tmp.filePath("quebrado.theme");
    QFile file(broken);
    assert(file.open(QIODevice::WriteOnly));
    file.write("{ isto nao e json");
    file.close();
    assert(!page.ImportFrom(broken));
    assert(!page.LastError().isEmpty());
    assert(SameTheme(page.Current(), saved));
}

// Teste 4 — busca por nome do campo ou do grupo.
void TestFilter() {
    std::cout << "[4] busca filtra campos e grupos..." << std::endl;
    ThemeEditorPage page(ThemePresets::SoftGraphite());
    page.ApplyFilter("radius");
    assert(page.IsFieldVisible("metrics.shape.radius_md_px"));
    assert(!page.IsFieldVisible("colors.surface.window"));
    page.ApplyFilter(QString::fromUtf8("Superfícies"));
    assert(page.IsFieldVisible("colors.surface.window"));
    assert(!page.IsFieldVisible("colors.brand.primary"));
    page.ApplyFilter(QString());
    assert(page.IsFieldVisible("colors.brand.primary"));
    assert(page.IsFieldVisible("metrics.shape.radius_md_px"));
}

// Teste 5 — sessao de preview: aplica na janela, reverte, destrutor reverte, Commit grava.
void TestPreviewSession() {
    std::cout << "[5] preview ao vivo, reverter, destrutor reverte, Commit grava..." << std::endl;
    Theme::ResetDefault();
    QMainWindow window;
    Theme::Apply(&window);
    const QString original_qss = window.styleSheet();

    ThemeSpec changed = ThemePresets::SoftGraphite();
    changed.colors.surface.window = "#0a0b0c";

    int refreshes = 0;
    {
        ThemePreviewSession session([&refreshes]() { ++refreshes; });
        assert(!session.HasChanges());
        session.Preview(changed);
        assert(session.HasChanges());
        assert(Theme::Active().colors.surface.window == "#0a0b0c");
        assert(window.styleSheet().contains("#0a0b0c"));
        session.Revert();
        assert(!session.HasChanges());
        assert(window.styleSheet() == original_qss);
        session.Preview(changed);
    }
    // Saiu sem Commit: o destrutor devolveu o original.
    assert(Theme::Active().colors.surface.window == ThemePresets::SoftGraphite().colors.surface.window);
    assert(window.styleSheet() == original_qss);
    assert(refreshes == 4);   // preview, reverter, preview, reversao do destrutor

    QTemporaryDir tmp;
    assert(tmp.isValid());
    const QString untouched = tmp.filePath("sem_mudanca.theme");
    {
        ThemePreviewSession session;
        assert(session.Commit(untouched));
    }
    assert(!QFile::exists(untouched));   // sem mudanca nao toca no disco

    const QString target = tmp.filePath("draw.theme");
    {
        ThemePreviewSession session;
        session.Preview(changed);
        assert(session.Commit(target));
        assert(!session.HasChanges());
    }
    assert(Theme::Active().colors.surface.window == "#0a0b0c");   // commit sobrevive ao destrutor
    ThemeSpec loaded;
    assert(ThemeStorage::LoadFromFile(target, loaded).ok);
    assert(SameTheme(loaded, changed));
    Theme::ResetDefault();
}

// Teste 6 — Preferencias reais: a aba Tema pre-visualiza ao vivo e Cancelar devolve tudo,
// sem gravar o draw.theme.
void TestPreferencesCancelReverts() {
    std::cout << "[6] Preferencias: preview ao vivo e Cancelar reverte sem gravar..." << std::endl;
    Theme::ResetDefault();
    const QString theme_file = ThemeStorage::DefaultFilePath();
    const bool file_existed = QFile::exists(theme_file);
    const QByteArray file_before = ReadFile(theme_file);

    StartMain window;
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    QApplication::processEvents();
    const QString original_qss = window.styleSheet();

    bool saw_page = false;
    bool live_applied = false;
    bool all_tabs = false;
    QTimer::singleShot(30, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog) {
            return;
        }
        auto* tabs = dialog->findChild<QTabWidget*>();
        all_tabs = tabs && tabs->count() == kPreferencesTabs;
        auto* page = dialog->findChild<ThemeEditorPage*>();
        saw_page = page != nullptr;
        if (page) {
            page->SetFieldText("colors.surface.window", "#010203");
            live_applied = Theme::Active().colors.surface.window == "#010203" &&
                           window.styleSheet().contains("#010203");
        }
        dialog->reject();
    });
    PreferencesDialog::Show(window);

    assert(saw_page);
    assert(all_tabs);
    assert(live_applied);
    assert(Theme::Active().colors.surface.window ==
           ThemePresets::SoftGraphite().colors.surface.window);
    assert(window.styleSheet() == original_qss);
    assert(QFile::exists(theme_file) == file_existed);
    assert(ReadFile(theme_file) == file_before);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestPageCoversSchema();
    TestEditsAreValidated();
    TestImportExport();
    TestFilter();
    TestPreviewSession();
    TestPreferencesCancelReverts();

    std::cout << "[PASS] ThemeEditor: all 6 checks passed." << std::endl;
    return 0;
}
