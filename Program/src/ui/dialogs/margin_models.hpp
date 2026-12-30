#pragma once

#include "../../tools/sheet_guides.hpp"
#include <vector>

class QComboBox;
class QString;

namespace Draw::MarginModels {

// F41i — modelos de margem de fábrica, na ordem em que aparecem.
enum class BuiltIn : int { A4 = 0, A5, B5, MangaB5, MangaB4 };
[[nodiscard]] const SheetMargins& Margins(BuiltIn model);

// Enche a lista: `first` (sem medidas), os de fábrica e os da pessoa. O dado de cada item é o índice em
// All(); o do primeiro é -1.
void Fill(QComboBox& combo, const QString& first, const std::vector<MarginTemplate>& own);
void Select(QComboBox& combo, const SheetMargins& margins, const std::vector<MarginTemplate>& own);
// O modelo escolhido na lista (nulo = o primeiro item). `is_own`: é da pessoa.
[[nodiscard]] const MarginTemplate* Chosen(const QComboBox& combo, const std::vector<MarginTemplate>& own,
                                           bool* is_own = nullptr);

} // namespace Draw::MarginModels
