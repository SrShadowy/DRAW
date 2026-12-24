#pragma once

#include <QCoreApplication>
#include <string_view>

namespace Draw {

// Texto de interface fora de uma classe com Q_OBJECT: UiText::tr("Texto em português").
// Em tabela estática, QT_TRANSLATE_NOOP("Draw::UiText", "Texto") e UiText::tr(item.texto) ao mostrar.
struct UiText {
    Q_DECLARE_TR_FUNCTIONS(Draw::UiText)

public:
    // Texto marcado no motor com DRAW_UI_TEXT (ver core/base/ui_text_mark.hpp).
    [[nodiscard]] static QString FromEngine(std::string_view text) {
        return tr(QByteArray(text.data(), static_cast<qsizetype>(text.size())).constData());
    }
};

} // namespace Draw
