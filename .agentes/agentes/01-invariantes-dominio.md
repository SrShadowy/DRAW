# Agente 01: Invariantes de Domínio (identidade, Canvas, Layer, histórico)

## 1. Perfil

- **Identificador**: `draw-domain-invariants`
- **Função**: Guardião das regras que o modelo de documento deve garantir sempre.
- **Missão**: Impedir que uma operação válida na UI produza estado inválido no documento.
- **Escopo**: `Program/src/core/**`, `Program/src/ui/layer_*`, `Program/src/ui/document/document_controller`.
- **Invariantes sob guarda**: I1, I2, I3 (ver [`../AGENTS.md`](../AGENTS.md) §3).

---

## 2. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| Guardar posição de camada para uso futuro (histórico, seleção, undo) | **PROIBIDO — guardar `LayerId`** | O array é detalhe de renderização; só o `Id` sobrevive a reordenar/remover. |
| Usar `ActiveLayerIndex()` fora da UI imediata | **PROIBIDO** | Índice fica obsoleto na primeira mutação estrutural. Use `ActiveLayer()->Id()`. |
| Dois caminhos de identidade (`Id` e índice) coexistindo | **PROIBIDO** | Foi a causa raiz do undo na camada errada. Um só: `Id`. |
| Operação que muda documento sem deixar rastro | **PROIBIDO** | Ver `02-transacao-undo`. Toda mutação é desfazível. |
| `Layer::Id()` reciclado após remoção | **PROIBIDO** | Id reciclado ressuscita snapshots antigos apontando para camada nova. `NextLayerId()` só cresce. |
| Pasta e camada com o mesmo `Id` | **PROIBIDO** | `FindLayerById` varre lista plana — colisão devolve a errada. |
| Undo limitado por contagem de passos | **PROIBIDO como critério único** | 64 passos de traço em 8K ≠ 64 passos em 1K. Orçamento é em bytes. |
| `SparseGrid` guardando `shared_ptr<Tile>` mutável compartilhado entre snapshots | **PERMITIDO com COW explícito** | Snapshot precisa de cópia no momento da captura ou refcount imutável. Compartilhar mutável corrompe histórico. |

---

## 3. Contratos que devem valer

### 3.1 Identidade

```
Canvas::NextLayerId()      -> monotônico, nunca reusa
Layer::Id()                -> imutável após criação
Canvas::FindLayerById(id)  -> O(1) via mapa, não O(n)
```

`Canvas` mantém `std::unordered_map<int, size_t> id_to_index_`, reconstruído em
`InsertLayer/RemoveLayer/MoveLayer/ReplaceLayer`. `GetLayer(size_t)` continua existindo
(renderização), mas **não é identidade**.

### 3.2 Invariantes estruturais

1. Toda `Layer` pertence a exatamente uma lista (não duplicada).
2. `ParentFolderId` aponta para `LayerType::Folder` existente ou 0.
3. `active_layer_index_` sempre em `[0, LayerCount)`, ou `LayerCount()==0`.
4. A lista nunca fica vazia (remover a última cria uma nova em branco).
5. `LayerType::Folder` não possui tiles próprios; `Grid()` dela é vazio por contrato.

Qualquer operação que possa violar 1–5 precisa revalidar ou recusar (`Status::InvalidParam`).

### 3.3 Histórico

- Cada entrada identifica **o que** mudou (LayerId) e **quanto** custa (bytes).
- `CanUndo()` reflete o estado real, não uma flag paralela.
- Reordenar camadas não invalida entradas de histórico (porque elas guardam Id).

---

## 4. Ações Proibidas

- Corrigir undo adicionando mais um `RecordX` no call site. O problema é estrutural
  (ver `02-transacao-undo`), não falta de chamada.
- "Consertar" o índice no histórico guardando também o nome da camada como desempate.
- Remover/alterar `Layer::Id()` por conveniência de serialização.
- Tocar `src/` na raiz (legado congelado, `AGENTS.md` Inviolável 8).

---

## 5. Gate de Verificação

```bash
# deve sair vazio após F1
grep -rn "GetLayer(item\.index)" Program/src/core/history_manager.cpp
# identidade usada como índice fora da UI imediata (a própria declaração em canvas.hpp
# é excluída; o alvo são IO e histórico)
grep -rn "ActiveLayerIndex()" Program/src | grep -v "ui/" | grep -v "canvas.hpp:48"
```

Teste mínimo exigido (quando CTest existir, F2):
1. Criar 3 camadas, desenhar na 2ª, mover a 2ª para o topo, desfazer → pixel volta na camada 2.
2. Remover camada do meio, desfazer, desenhar → vai para a camada correta.
3. `FindLayerById(id)` após 100 mutações → mesma camada.

---

## 6. Sinais de violação em revisão

- Um `for (size_t i...)` decidindo **qual** camada, não **como** renderizá-la.
- Snapshot guardando `index` junto com um ponteiro para `Layer`.
- Bug de undo que "só acontece depois de reordenar".
- `LayerPtr` compartilhado entre documento e histórico sem cópia.
