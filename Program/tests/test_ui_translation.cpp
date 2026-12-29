// Tradução da interface: o draw_en.ts não tem buraco, o draw_en.qm embutido foi gerado dele, os
// textos das telas do Designer estão lá e a troca de idioma aparece na janela.
#include "src/ui/common/app_language.hpp"
#include "src/ui/preferences/preferences_dialog.hpp"
#include "src/ui/workspace/user_settings_store.hpp"
#include "../src/ui/main_window/startmain.h"

#include "src/brush/brush_manager.hpp"
#include "src/net/coop_session.hpp"
#include "src/ui/brush/brush_editor_dialog.hpp"
#include "src/ui/common/ui_text.hpp"
#include "src/ui/coop/coop_invite_dialog.hpp"
#include "src/ui/coop/coop_room_panel.hpp"
#include "src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/coop/coop_server_dialog.hpp"
#include "../src/net/coop_room_server.hpp"
#include "src/ui/dialogs/about_dialog.hpp"
#include "src/ui/dialogs/export_dialog.hpp"
#include "src/ui/dialogs/log_viewer_dialog.hpp"
#include "src/ui/dialogs/new_canvas_dialog.hpp"
#include "src/ui/dialogs/reference_window.h"
#include "src/ui/dialogs/selection_morph_dialog.hpp"
#include "src/ui/document/history_panel_widget.hpp"
#include "src/ui/tool_panels/tool_panel_widget.hpp"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QKeySequenceEdit>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QXmlStreamReader>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

struct Entry {
    QString context;
    QString source;
    QString comment;   // distingue dois sentidos do mesmo texto: tr("Formato:", "arquivo")
    QString translation;
    bool finished = true;
};

// Pasta dada pelo CMake: com o ccache do GitHub Actions o __FILE__ vira caminho relativo.
QDir ProgramFolder() {
    return QDir(QStringLiteral(DRAW_TEST_PROGRAM_DIR));
}

std::vector<Entry> ReadTs() {
    QFile file(ProgramFolder().filePath("resources/i18n/draw_en.ts"));
    assert(file.open(QIODevice::ReadOnly));
    QXmlStreamReader xml(&file);
    std::vector<Entry> entries;
    QString context;
    Entry entry;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        if (xml.name() == QLatin1String("name")) {
            context = xml.readElementText();
        } else if (xml.name() == QLatin1String("source")) {
            entry = Entry{context, xml.readElementText(), QString(), QString(), true};
        } else if (xml.name() == QLatin1String("comment")) {
            entry.comment = xml.readElementText();
        } else if (xml.name() == QLatin1String("translation")) {
            entry.finished = !xml.attributes().hasAttribute("type");
            entry.translation = xml.readElementText();
            entries.push_back(entry);
        }
    }
    assert(!xml.hasError());
    return entries;
}

QStringList Placeholders(const QString& text) {
    static const QRegularExpression pattern("%[0-9]");
    QStringList found;
    auto it = pattern.globalMatch(text);
    while (it.hasNext()) {
        found << it.next().captured();
    }
    found.sort();
    return found;
}

QString Translate(const Entry& entry) {
    return QCoreApplication::translate(entry.context.toUtf8().constData(), entry.source.toUtf8().constData(),
                                       entry.comment.isEmpty() ? nullptr : entry.comment.toUtf8().constData());
}

void TestEveryEntry(const std::vector<Entry>& entries) {
    std::cout << "[1] cada texto do .ts está traduzido e igual ao do programa..." << std::endl;
    assert(!entries.empty());
    assert(InstallUiLanguage(UiLanguage::English));
    for (const Entry& entry : entries) {
        const bool good = entry.finished && !entry.translation.isEmpty() &&
                          Placeholders(entry.source) == Placeholders(entry.translation) &&
                          Translate(entry) == entry.translation;
        if (!good) {
            std::cerr << "rode scripts/update_translations.sh: " << entry.context.toStdString() << " / "
                      << entry.source.toStdString() << std::endl;
        }
        assert(good);
    }
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
    for (const Entry& entry : entries) {
        assert(Translate(entry) == entry.source);
    }
}

void TestFormsAreCovered(const std::vector<Entry>& entries) {
    std::cout << "[2] textos das telas do Designer estão no .ts..." << std::endl;
    QSet<QString> known;
    for (const Entry& entry : entries) {
        known.insert(entry.context + '\n' + entry.source);
    }
    const QDir forms(ProgramFolder().filePath("src/ui/forms"));
    const QStringList names = forms.entryList({"*.ui"}, QDir::Files);
    assert(!names.isEmpty());
    for (const QString& name : names) {
        QFile file(forms.filePath(name));
        assert(file.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&file);
        QString context;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) {
                continue;
            }
            if (context.isEmpty() && xml.name() == QLatin1String("class")) {
                context = xml.readElementText();
            } else if (xml.name() == QLatin1String("string")) {
                const bool translatable = xml.attributes().value("notr") != QLatin1String("true");
                const QString text = xml.readElementText();
                if (translatable && !text.isEmpty() && !known.contains(context + '\n' + text)) {
                    std::cerr << "rode scripts/update_translations.sh: " << name.toStdString() << " / "
                              << text.toStdString() << std::endl;
                    assert(false);
                }
            }
        }
    }
}

// Duas entradas do mesmo menu com a mesma tecla de acesso (Alt+letra): o Qt só alterna entre elas.
bool AccessKeysAreUnique(const QList<QAction*>& actions) {
    QSet<QChar> keys;
    for (QAction* action : actions) {
        const QString text = action->text();
        const qsizetype mark = text.indexOf('&');
        if (mark >= 0 && mark + 1 < text.size()) {
            const QChar key = text.at(mark + 1).toLower();
            if (keys.contains(key)) {
                std::cerr << "tecla de acesso repetida: " << text.toStdString() << std::endl;
                return false;
            }
            keys.insert(key);
        }
        if (action->menu() && !AccessKeysAreUnique(action->menu()->actions())) {
            return false;
        }
    }
    return true;
}

// Textos em português cuja tradução é outra: um deles na tela em inglês é texto sem traduzir, com
// ou sem acento.
constexpr int kMinCheckedChars = 3;   // "a", "%1": curto demais para acusar

QSet<QString>& PortugueseSources() {
    static QSet<QString> sources;
    return sources;
}

void RememberSources(const std::vector<Entry>& entries) {
    QSet<QString> english;
    for (const Entry& entry : entries) {
        english.insert(entry.translation);
    }
    for (const Entry& entry : entries) {
        if (entry.source.size() >= kMinCheckedChars && !english.contains(entry.source)) {
            PortugueseSources().insert(entry.source);
        }
    }
}

// Texto em português num controle da janela em inglês = faltou tr() no código (o .ts não tem como saber).
bool ShowsPortuguese(const QWidget& root) {
    bool found = false;
    static const QRegularExpression accent("[ãõçáéíóúâêôà]", QRegularExpression::CaseInsensitiveOption);
    for (const QWidget* widget : root.findChildren<QWidget*>()) {
        if (widget->objectName() == "language") {
            continue;   // cada língua aparece no próprio nome
        }
        QStringList texts{widget->toolTip()};
        if (const auto* label = qobject_cast<const QLabel*>(widget)) {
            texts << label->text();
        } else if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) {
            texts << button->text();
        } else if (const auto* group = qobject_cast<const QGroupBox*>(widget)) {
            texts << group->title();
        } else if (const auto* edit = qobject_cast<const QLineEdit*>(widget)) {
            texts << edit->placeholderText();
        } else if (const auto* combo = qobject_cast<const QComboBox*>(widget);
                   combo) {
            for (int i = 0; i < combo->count(); ++i) {
                texts << combo->itemText(i);
            }
        } else if (const auto* tabs = qobject_cast<const QTabWidget*>(widget)) {
            for (int i = 0; i < tabs->count(); ++i) {
                texts << tabs->tabText(i) << tabs->tabToolTip(i);
            }
        } else if (const auto* tree = qobject_cast<const QTreeWidget*>(widget)) {
            for (int column = 0; column < tree->columnCount(); ++column) {
                texts << tree->headerItem()->text(column);
            }
            for (QTreeWidgetItemIterator it(const_cast<QTreeWidget*>(tree)); *it != nullptr; ++it) {
                texts << (*it)->text(0) << (*it)->toolTip(0);
            }
        }
        for (const QString& text : texts) {
            if (text.contains(accent) || PortugueseSources().contains(text)) {
                std::cerr << "sem tr(): " << text.toStdString() << std::endl;
                found = true;
            }
        }
    }
    return found;
}

// Os textos do próprio Qt: em português nos botões e nos campos de atalho, e em inglês de volta.
void TestQtTexts() {
    std::cout << "[6] textos do Qt nas duas línguas..." << std::endl;
    const auto shows = [](const QString& cancel, const QString& shortcut) {
        const QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        const QKeySequenceEdit keys;
        return box.button(QDialogButtonBox::Cancel)->text().remove('&') == cancel &&
               keys.findChild<QLineEdit*>()->placeholderText() == shortcut;
    };
    assert(InstallUiLanguage(UiLanguage::English));
    assert(shows("Cancel", "Press shortcut"));
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
    assert(shows("Cancelar", "Tecle aqui"));
}

// Janelas que se montam sozinhas, sem abrir.
void TestDialogs() {
    std::cout << "[4] diálogos em inglês..." << std::endl;
    assert(InstallUiLanguage(UiLanguage::English));
    ExportDialog::Source source;
    source.document = std::make_shared<Canvas>(64, 64);
    source.name = "drawing";
    std::vector<std::unique_ptr<QWidget>> dialogs;
    dialogs.push_back(std::make_unique<ExportDialog>(ExportSettings{}, source));
    dialogs.push_back(std::make_unique<AboutDialog>(AboutDialog::DialogType::Program));
    dialogs.push_back(std::make_unique<NewCanvasDialog>());
    dialogs.push_back(std::make_unique<LogViewerDialog>());
    dialogs.push_back(std::make_unique<SelectionMorphDialog>(true));
    dialogs.push_back(std::make_unique<CoopRoomsDialog>(CoopRoomsDialog::Page::Home, "Ana", QString(), QString()));
    dialogs.push_back(std::make_unique<CoopServerDialog>(Coop::RoomServerUrl()));
    CoopInvitation invitation;
    invitation.room_id = "KXPT7M2Q";
    invitation.room_server = QUrl("https://rooms.example");
    dialogs.push_back(std::make_unique<CoopInviteDialog>(invitation));
    dialogs.push_back(std::make_unique<CoopInviteDialog>(CoopInvitation{}));
    dialogs.push_back(std::make_unique<CoopRoomPanel>());
    dialogs.push_back(std::make_unique<reference_window>());
    for (const auto& dialog : dialogs) {
        assert(!ShowsPortuguese(*dialog));
        assert(!PortugueseSources().contains(dialog->windowTitle()));
    }
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
}

// Texto que nasce no motor e na rede: o nome novo já sai no idioma; o do histórico fica em português
// no dado e é traduzido ao mostrar.
void TestEngineTexts() {
    std::cout << "[5] textos do motor e da sala..." << std::endl;
    assert(Canvas(64, 64).GetLayer(0)->Name() == "Camada 1");
    assert(InstallUiLanguage(UiLanguage::English));
    assert(Canvas(64, 64).GetLayer(0)->Name() == "Layer 1");
    assert(UiText::FromEngine("Balde de Tinta") == "Paint Bucket");
    assert(Coop::DescribeReject(Coop::RejectReason::WrongPassword) == "Wrong password.");
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
    // Sem escolha guardada vale o idioma do sistema, e nunca fica "sem escolha".
    assert(ResolveUiLanguage(UiLanguage::Unset) != UiLanguage::Unset);
    assert(ResolveUiLanguage(UiLanguage::English) == UiLanguage::English);
}

void TestWindow() {
    std::cout << "[3] menus e Preferências em inglês, com o idioma escolhido..." << std::endl;
    assert(InstallUiLanguage(UiLanguage::English));
    {
        StartMain window;
        const QList<QAction*> menus = window.menuBar()->actions();
        const auto has_menu = [&menus](const char* title) {
            return std::any_of(menus.begin(), menus.end(), [title](QAction* act) { return act->text() == title; });
        };
        assert(has_menu("&File"));          // do Designer
        assert(has_menu("&Connection"));    // criado no código
        QAction* rotate = window.findChild<QAction*>("actionGirarCanvas180");
        assert(rotate && rotate->text() == "Rotate Canvas &180°");

        UserSettings settings = window.SettingsStore().Settings();
        settings.language = UiLanguage::English;
        window.SettingsStore().SetSettings(settings);
        for (const ToolId tool : {ToolId::Bucket, ToolId::Gradient, ToolId::Liquify, ToolId::Shape, ToolId::Ruler,
                                  ToolId::SelectWand, ToolId::Move, ToolId::LineworkPen, ToolId::Brush}) {
            window.findChild<ToolPanelWidget*>()->SelectTool(tool);
            assert(!ShowsPortuguese(window));
        }
        const BrushEditorDialog editor(BrushManager::Instance().Presets().front());
        assert(!ShowsPortuguese(editor));
        assert(window.windowTitle().contains("Untitled"));

        // O passo do histórico fica em português no dado; a lista mostra em inglês.
        window.GetCanvasWidget()->SelectAll();
        assert(window.GetCanvasWidget()->History().UndoItems().back().description == "Selecionar Tudo");
        assert(!ShowsPortuguese(*window.GetHistoryPanelWidget()));

        // Pelo caminho do menu: o diálogo é modal, então quem troca o idioma e confirma é o timer.
        bool seen = false;
        QTimer::singleShot(0, &window, [&seen]() {
            QWidget* dialog = QApplication::activeModalWidget();
            assert(dialog && dialog->windowTitle() == "Preferences");
            assert(!ShowsPortuguese(*dialog));   // todas as páginas, com a lista de atalhos e a do tema
            auto* language = dialog->findChild<QComboBox*>("language");
            assert(language && language->currentData().toInt() == static_cast<int>(UiLanguage::English));
            language->setCurrentIndex(language->findData(static_cast<int>(UiLanguage::PortugueseBrazil)));
            seen = true;
            qobject_cast<QDialog*>(dialog)->accept();
        });
        assert(PreferencesDialog::Show(window) && seen);
        assert(window.SettingsStore().Settings().language == UiLanguage::PortugueseBrazil);
        window.SettingsStore().ResetToDefaults();
        assert(window.SettingsStore().Settings().language == UiLanguage::PortugueseBrazil);
        assert(AccessKeysAreUnique(menus));
        window.SettingsStore().SetSettings(settings);   // inglês outra vez, para a leitura abaixo
    }
    // O que o main.cpp faz ao abrir: lê o idioma do mesmo arquivo que as Preferências gravam.
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
    InstallSavedUiLanguage();
    assert(QCoreApplication::translate("StartMain", "&Arquivo") == "&File");
    assert(InstallUiLanguage(UiLanguage::PortugueseBrazil));
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);
    const std::vector<Entry> entries = ReadTs();
    TestEveryEntry(entries);
    TestFormsAreCovered(entries);
    RememberSources(entries);
    TestWindow();
    TestDialogs();
    TestEngineTexts();
    TestQtTexts();
    std::cout << "OK" << std::endl;
    return 0;
}
