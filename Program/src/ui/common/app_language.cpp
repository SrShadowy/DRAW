#include "app_language.hpp"
#include "../../core/base/logger.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../../io/user_settings_io.hpp"
#include "../workspace/user_settings_store.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QStandardPaths>
#include <QTranslator>

// Fora do namespace, como em app_appearance.cpp: o .qrc mora numa biblioteca estática.
static void InitDrawTranslations() {
    Q_INIT_RESOURCE(draw_resources);
}

namespace Draw {

namespace {

constexpr char kEnglishPath[] = ":/i18n/draw_en.qm";
// O português do DRAW está no código; o que falta é o do próprio Qt (Cancelar, escolher arquivo...).
constexpr char kQtPortuguesePath[] = ":/i18n/qt_pt.qm";

QTranslator& EnglishTranslator() {
    static QTranslator* translator = new QTranslator(qApp);
    return *translator;
}

QTranslator& QtPortugueseTranslator() {
    static QTranslator* translator = new QTranslator(qApp);
    return *translator;
}

bool Install(QTranslator& translator, const char* path) {
    if (translator.isEmpty() && !translator.load(QString::fromLatin1(path))) {
        LOG_WARN("App", "Tradução não carregou: {}", path);
        return false;
    }
    return QCoreApplication::installTranslator(&translator);
}

std::string TranslateForEngine(const char* context, const char* text) {
    return QCoreApplication::translate(context, text).toStdString();
}

} // namespace

UiLanguage ResolveUiLanguage(UiLanguage saved) {
    if (saved != UiLanguage::Unset) {
        return saved;
    }
    const QStringList system = QLocale::system().uiLanguages();
    const bool portuguese = !system.isEmpty() && system.front().startsWith(QLatin1String("pt"), Qt::CaseInsensitive);
    return portuguese ? UiLanguage::PortugueseBrazil : UiLanguage::English;
}

bool InstallUiLanguage(UiLanguage language) {
    InitDrawTranslations();
    g_ui_text_translator.store(&TranslateForEngine);
    QCoreApplication::removeTranslator(&EnglishTranslator());
    QCoreApplication::removeTranslator(&QtPortugueseTranslator());
    return ResolveUiLanguage(language) == UiLanguage::English
               ? Install(EnglishTranslator(), kEnglishPath)
               : Install(QtPortugueseTranslator(), kQtPortuguesePath);
}

void InstallSavedUiLanguage() {
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    UserSettings settings;
    // Primeira abertura (sem arquivo): settings fica no padrão, "sem escolha".
    (void)UserSettingsIO::Load(folder.filePath(QString::fromLatin1(kUserSettingsFileName)).toStdString(), settings);
    InstallUiLanguage(settings.language);
}

} // namespace Draw
