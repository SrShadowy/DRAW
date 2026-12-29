#pragma once

namespace Draw {

class CanvasWidget;
struct BrushParams;

// F65: com "Não atravessar as linhas" ligado e nenhuma camada de referência visível, a borracha apaga
// normalmente. Diz isso no canto do canvas: sem o aviso, parece que a opção não funciona.
void WarnIfStrokeAreaHasNoLines(CanvasWidget& widget, const BrushParams& params);

} // namespace Draw
