#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS padrão para QPushButton e seus estados.
[[nodiscard]] QString BuildButtonStyle(const ThemeSpec& spec);

/// Constrói estilo semântico de botão de ação primária (CTA de modal).
[[nodiscard]] QString BuildPrimaryActionButtonStyle(const ThemeSpec& spec,
                                                    int pad_v_px,
                                                    int pad_h_px,
                                                    int radius_px);

/// Constrói estilo semântico de botão secundário neutro.
[[nodiscard]] QString BuildSecondaryActionButtonStyle(const ThemeSpec& spec,
                                                      int pad_v_px,
                                                      int pad_h_px,
                                                      int radius_px);

/// Constrói estilo semântico de botão de confirmação / sucesso.
[[nodiscard]] QString BuildSuccessActionButtonStyle(const ThemeSpec& spec,
                                                    int pad_v_px,
                                                    int pad_h_px,
                                                    int radius_px);

} // namespace Draw::ThemeFields
