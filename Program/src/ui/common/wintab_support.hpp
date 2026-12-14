#pragma once

namespace Draw {

// Windows: escolhe a API da mesa usada pelo Qt. `true` lê por WinTab (wintab32.dll) — é o caminho
// que continua entregando pressão quando "Enable Windows Ink" está desmarcado no driver; `false`
// é o padrão do Qt 6 (WM_POINTER/Windows Ink). Chamar depois do QApplication existir. A troca é
// imediata no Qt, mas o driver pode só refletir no próximo evento; reiniciar o DRAW é o caminho
// garantido. Fora do Windows não faz nada.
void ApplyWinTabPreference(bool use_wintab);

} // namespace Draw
