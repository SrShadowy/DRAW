#pragma once

#include <atomic>
#include <string>

// Textos em português que nascem no motor (sem Qt) e aparecem para a pessoa. As duas formas são
// achadas pelo scripts/update_translations.sh.

// Só marca: o valor segue em português no dado (passo do histórico, nome de pincel de fábrica) e a
// interface traduz ao mostrar, com UiText::FromEngine.
#define DRAW_UI_TEXT(context, text) text

namespace Draw {

// Quem traduz é a interface, que instala a função ao escolher o idioma. Precisa aceitar chamadas de
// qualquer thread.
using UiTextTranslator = std::string (*)(const char* context, const char* text);
inline std::atomic<UiTextTranslator> g_ui_text_translator{nullptr};

// Traduz na hora: para texto que já nasce pronto (erro de leitura, nome da camada nova). Sem
// interface, ou sem tradução, devolve o português.
[[nodiscard]] inline std::string TranslateUiText(const char* context, const char* text) {
    const UiTextTranslator translate = g_ui_text_translator.load();
    return translate ? translate(context, text) : std::string(text);
}

} // namespace Draw
