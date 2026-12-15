#pragma once

#include "../canvas/canvas.hpp"
#include "../history/history_manager.hpp"

namespace Draw {

// F21h (ADR 002) — "Secar camada" / "Secar tudo": apaga o plano de umidade numa transação (um
// passo do desfazer). `layer_id` = kDryAllLayers seca todas as camadas. Devolve true se havia
// umidade para secar. A cor não muda: só a pega dos próximos traços.
inline constexpr int kDryAllLayers = -1;
bool DryWetPaint(Canvas& canvas, HistoryManager& history, int layer_id);

// Alguma célula ainda molhada na camada (ou em qualquer camada, com kDryAllLayers)?
[[nodiscard]] bool HasWetPaint(const Canvas& canvas, int layer_id);

} // namespace Draw
