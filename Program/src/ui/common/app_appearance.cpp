#include "app_appearance.hpp"
#include "../../core/base/logger.hpp"
#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include <QString>
#include <QStyleFactory>

// Fora do namespace: Q_INIT_RESOURCE não pode ser chamado de dentro de um. Necessário porque o
// .qrc mora numa biblioteca estática (draw_ui) e o ligador descartaria o registro automático.
static void InitDrawResources() {
    Q_INIT_RESOURCE(draw_resources);
}

namespace Draw {

namespace {

constexpr const char* kBaseStyleName = "Fusion";
constexpr const char* kAppIconPath = ":/icons/draw.png";
constexpr const char* kDesktopFileName = "draw";   // packaging/draw.desktop, sem a extensão
constexpr const char* kBundledFontPaths[] = {
    ":/fonts/NotoSans-Regular.ttf",
    ":/fonts/NotoSans-Bold.ttf",
};

} // namespace

void InstallAppAppearance() {
    InitDrawResources();
    QApplication::setStyle(QStyleFactory::create(QString::fromLatin1(kBaseStyleName)));
    QApplication::setWindowIcon(QIcon(QString::fromLatin1(kAppIconPath)));
    QApplication::setDesktopFileName(QString::fromLatin1(kDesktopFileName));
    for (const char* path : kBundledFontPaths) {
        if (QFontDatabase::addApplicationFont(QString::fromLatin1(path)) < 0) {
            LOG_WARN("App", "Fonte embutida não carregou: {}", path);
        }
    }
}

} // namespace Draw
