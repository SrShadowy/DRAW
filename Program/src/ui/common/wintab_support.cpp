#include "wintab_support.hpp"
#include "../../core/base/logger.hpp"

// O seletor de API da mesa vive num cabeçalho privado do Qt. Se o Qt instalado não trouxer o pacote
// GuiPrivate, o DRAW compila sem o recurso em vez de quebrar o build do Windows.
#if defined(_WIN32) && __has_include(<QtGui/private/qguiapplication_p.h>)
#define DRAW_HAS_WINTAB_SWITCH 1
#include <QGuiApplication>
#include <QtGui/private/qguiapplication_p.h>
#endif

namespace Draw {

void ApplyWinTabPreference(bool use_wintab) {
#if defined(DRAW_HAS_WINTAB_SWITCH)
    if (!qGuiApp) {
        return;
    }
    auto* app = qGuiApp->nativeInterface<QNativeInterface::Private::QWindowsApplication>();
    if (!app) {
        LOG_WARN("WinTab", "interface nativa do Windows indisponível; a opção foi ignorada");
        return;
    }
    if (!app->setWinTabEnabled(use_wintab)) {
        LOG_WARN("WinTab", "não foi possível {} a leitura por WinTab", use_wintab ? "ativar" : "desativar");
    } else if (use_wintab) {
        LOG_INFO("WinTab", "mesa sendo lida por WinTab (Windows Ink pode ficar desligado no driver)");
    }
#elif defined(_WIN32)
    if (use_wintab) {
        LOG_WARN("WinTab", "compilado sem o pacote privado do Qt; a opção WinTab não tem efeito");
    }
#else
    (void)use_wintab;
#endif
}

} // namespace Draw
