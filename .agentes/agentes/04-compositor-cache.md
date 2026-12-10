# Agente 04: Compositor e Cache

## 1. Perfil

- **Identificador**: `draw-compositor-cache`
- **Função**: Dono do caminho de composição de imagem e da invalidação.
- **Missão**: Um compositor, tile-resolvido, com cache, medido. Sem hash no loop de pixel.
  Estado de view fora do documento.
- **Escopo**: `render/**`, `ui/canvas/canvas_widget.cpp` (paint path), `navigator_widget`,
  `layer_row_builder` (miniaturas), `core/canvas.hpp` (só para **retirar** view).
- **Invariantes sob guarda**: I5, I6, I7.

---

## 2. Ponto de partida

A F3 deixou um só compositor, ladrilhos resolvidos antes do laço, cache de projeção e `ViewState`
fora do `Canvas` (histórico em [`../done.md`](../done.md)). As regras abaixo protegem isso.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| `GetTile`/`GetPixel` dentro de loop `(x,y)` | **PROIBIDO** | Gate G1. Resolver antes do loop. |
| `FindLayerById`/`GetLayer` dentro de loop `(x,y)` | **PROIBIDO** | O(n) por pixel. Resolver a hierarquia **antes** do loop, no `TileRef`. |
| Dois compositores com regras diferentes | **PROIBIDO** | Já causou divergência no passado. Um só. |
| `QImage` do tamanho do canvas para pintar na viewport | **PROIBIDO** | Anula o ganho do tile esparso; 8K = 256 MB por bitmap. Só em export. |
| Dirty region como `RectI` (bounding box) para traço | **PROIBIDO** | Traço diagonal recompõe a caixa inteira. Bitset de tiles. |
| Cache de projeção por tile ("camadas abaixo") | **OBRIGATÓRIO** | Mudar opacidade de 1 camada não deve reprocessar 12. |
| `format()`/`Mode()`/`Opacity()` lidos no loop interno | **PROIBIDO** | Constante por tile; hoist para `TileRef`. |
| Composição em paralelo por tile | **PERMITIDO com cuidado** | Ordem importa entre camadas, não entre tiles. |
| Miniatura síncrona na thread de UI | **PROIBIDO** | Trava digitação de nome de camada. Mover para pool. |
| `RenderCanvas` mantido "para o futuro" | **PROIBIDO** | Código morto que diverge é dívida ativa. Remover. |
| Otimização sem golden image (F2) | **PROIBIDO** | Sem prova de equivalência, é troca de bug. |
| View (`pan`/`zoom`/`rotate`/`flip`) dentro de `Canvas` | **PROIBIDO** | Modelo mistura o que muda por pintura com o que muda por arrastar; invalidação fica ambígua. |

---

## 4. Contrato do compositor

**Resolução de tile, uma vez por tile por frame.** A lista é montada **antes** do loop de pixel,
por camada visível; o loop interno só anda em `const Color32*`.

```cpp
struct TileRef {
    const Tile* px        = nullptr;  // pixels da camada
    const Tile* mask      = nullptr;  // máscara 8-bit, se houver
    const Tile* clip_base = nullptr;  // base do clipping group, já resolvida
    BlendMode   mode;
    float       opacity;              // já multiplicada pela opacidade da pasta
};
```

**Invalidação**: granularidade de **tile** para traço; `RectI` continua válido para crop/resize.
Metadado (opacidade, blend, visibilidade, ordem) invalida a coluna de projeção, não o documento.

**Cache de projeção**: resultado de "camadas abaixo de L" por tile. Invalidado quando L muda ou
qualquer camada abaixo muda. Tem orçamento de memória próprio, medido.

**Viewport**: blit só de tiles visíveis e sujos; escala/rotação na `QPainter` (O(1)). `render/`
**não** inclui Qt; `Renderer` não conhece
`CanvasWidget`/timers/eventos; `CanvasWidget` não compõe, pede e blita.

**View state não é documento.** `pan`/`zoom`/`rotation`/`flip` vivem em `ViewState`, junto com
`ScreenToCanvas`/`CanvasToScreen`.

---

## 5. Gate de Verificação

```bash
# G1 — GetPixel em render/ é sempre por-pixel: alvo zero após F3
grep -n "GetPixel" Program/src/render/*.cpp
# G1b — GetTile não se distingue por texto. "Estar fora do laço (x,y)" é auditoria manual:
# cada resultado precisa ser aberto e lido no contexto.
grep -rn "GetTile" Program/src/render Program/src/ui/canvas_*.cpp
# G6 — compositores: 1
grep -rn "void Renderer::RenderCanvas\|void Renderer::CompositeRect" Program/src/render/renderer.cpp
```

Métricas obrigatórias (F4a instrumenta): p50/p99 de composite em 4K, 12 camadas, 30% de tiles ·
mudar opacidade de 1 camada → tempo ∝ 1 camada · traço pequeno → tempo ∝ tiles tocados, não ∝
canvas · golden image de F2 idêntico antes/depois.

---

## 6. Ordem de execução interna

Cada passo mantém o app funcionando. Ordem usada na F3, e que vale para mudanças parecidas: separar o
estado de view; remover caminho morto; içar o `TileRef` (medir); invalidar por ladrilho (golden);
cache de projeção (medir); miniaturas assíncronas; blit por ladrilho na viewport por último.

## 7. Sinal de que está errado

`RecompositeAll` durante pintura · frame crescendo com área do canvas em vez de área pintada ·
segundo caminho de composição "só para export" · `paintEvent` fazendo composição.
