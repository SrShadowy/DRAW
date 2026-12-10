#pragma once

#include "canvas.hpp"

namespace Draw {

// Copia PROFUNDA e independente de um Canvas, para consumo em worker thread.
// Layer::Clone() copia grid, mascara e LineworkModel; Selection e metadados tambem.
// O documento original pode continuar sendo desenhado enquanto o snapshot e serializado
// (sem isso, o worker leria um SparseGrid em mutacao = data race).
[[nodiscard]] CanvasPtr DeepCopyCanvas(const Canvas& src);

// Snapshot do documento SEM copiar pixel: as camadas dividem os ladrilhos com o original
// (Layer::CloneSharingTiles). Custa um ponteiro por ladrilho em vez de uma cópia do documento.
// Regras de uso:
//  - o snapshot é para LEITURA (serializar em worker thread);
//  - o original pode continuar sendo editado: cada ladrilho que ele for escrever é copiado antes,
//    então o snapshot continua mostrando o estado do instante em que foi tirado;
//  - o snapshot deve ser LIBERADO NA THREAD QUE EDITA o original (a da interface), entre um evento e
//    outro: assim um ladrilho antigo nunca some no meio de uma função que ainda o lê.
[[nodiscard]] CanvasPtr ShareCanvasSnapshot(const Canvas& src);

// Carimbo do estado do documento, sem ler pixel: junta Canvas::ModificationCount() com as revisões de
// camadas, ladrilhos e seleção. Carimbos iguais = nada mudou entre as duas leituras. Serve para não
// repetir trabalho caro (autosave); não é hash do conteúdo e não vale entre documentos diferentes.
[[nodiscard]] uint64_t CanvasChangeStamp(const Canvas& canvas) noexcept;

} // namespace Draw
