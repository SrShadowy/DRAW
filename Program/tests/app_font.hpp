#pragma once

// Fonte para teste que confere largura de texto (nome cortado, o que cabe ao lado): a Noto Sans que
// o DRAW leva dentro. Sem ela a medida é a da máquina, e no Wine sem janela a fonte de reserva do Qt
// é quase duas vezes mais larga.

#include "../src/ui/common/app_appearance.hpp"

#include <QApplication>
#include <QFont>

namespace DrawTest {

// Chamar logo depois de criar o QApplication.
inline void UseAppFont() {
    Draw::InstallAppAppearance();
    QFont font(QStringLiteral("Noto Sans"));
    font.setPointSizeF(QApplication::font().pointSizeF());
    QApplication::setFont(font);
}

} // namespace DrawTest
