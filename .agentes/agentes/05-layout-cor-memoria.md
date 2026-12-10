# Agente 05: Layout de Cor, Tile e Memória

## 1. Perfil

- **Identificador**: `draw-layout-color-memory`
- **Função**: Dono do layout de dados de pixel e do orçamento de RAM.
- **Missão**: Um único layout de alfa, tiles podados, custo de memória medido e visível.
- **Escopo**: `Program/src/core/types.hpp`, `tile.*`, `sparse_grid.*`, `Program/src/render/blend*`,
  `Program/src/io/**`.
- **Invariantes sob guarda**: I4, I9, I10.

---

## 2. Ponto de partida

Alfa *straight* no armazenamento, pré-multiplicado só na fronteira
([ADR-001](../adr/001-layout-alfa-straight-premultiplied.md)); ladrilhos podados desde a F5a.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| Misturar straight e premultiplied no mesmo pipeline | **PROIBIDO** | A conversão fica só na fronteira (ADR-001). |
| Migrar para premultiplied sem medir | **PROIBIDO** | Custo alto (tile, IO, brush, export). Só com número de F4a/F3 mostrando que a divisão pesa. |
| Migrar para premultiplied **depois de F3/F4a** e com golden image | **RECOMENDADO se justificado** | Remove divisão, casa com GPU, simplifica composição. É F5b, não F5a. |
| Podar tiles vazios | **OBRIGATÓRIO independente de alfa** | I4 não depende da decisão de layout. Segurar poda "porque talvez mude o layout" é erro de sequenciamento. |
| `Color32` ganhar campos novos (ex.: `a` premul + `coverage`) | **PROIBIDO** | Duplica verdade. Um significado por campo. |
| Tiles transparentes permanecerem na grade | **PROIBIDO** após apagar/undo | `PruneEmptyTiles` deve ser chamado; senão a RAM só cresce. |
| Orçamento de memória por contagem de tiles | **PROIBIDO** | 256 KB/tile é constante hoje, mas não é contrato. Contar bytes. |
| Gravar flag de máscara sem gravar máscara | **PROIBIDO** | Corrupção lógica no formato nativo. |
| 16-bit por canal | **ADIADO** | Fase própria após F5b; não misturar com migração de alfa. |
| `float` no pipeline de blend, `uint8` no armazenamento | **PERMITIDO** | Contrato atual; documentar onde converte. |

---

## 4. Contrato de memória

1. **Canvas vazio = ~0 bytes de pixel.** Tiles só existem onde há pixel não transparente.
2. **Apagar devolve RAM.** `PruneEmptyTiles` no fim de operações destrutivas e de undo.
3. **Custo visível.** `Canvas::TotalMemoryBytes()` já existe (`core/canvas.cpp:273`) — deve
   aparecer na UI de diagnóstico e no log ao salvar.
4. **Histórico tem orçamento próprio**, em bytes, separado da imagem.
5. **Sem alocação no caminho de pintura** para tiles já existentes (COW só no primeiro toque).

---

## 5. Contrato de cor (F5b — registrado no ADR-001)

O ADR-001 manteve o straight. Se alguém propuser migrar, o novo ADR deve responder:

- onde converte (IO? brush? composite?)
- o que acontece com `Color32(0,0,0,0)` vs cor com alfa 0
- como o `.draw` versiona essa mudança (versão do arquivo + migração de leitura)
- qual o impacto em `sai2_reader/writer` (que já lida com premultiplied 16-bit)
- tolerância de golden image aceitável

**Regra**: não migrar sem esse ADR escrito. Mudança de layout sem plano de leitura retroativa
quebra arquivo de usuário.

---

## 6. Formato de arquivo — regras

- `.draw` é o formato de trabalho; `.sai2` é interoperabilidade.
- **Invariante I10**: abrir `.sai2` com blend/clipping/pasta e salvar não pode perder dado
  silenciosamente. Enquanto o writer não representar, deve **avisar**.
- Flag de máscara só é gravada se a máscara for gravada.
- Round-trip test obrigatório antes de qualquer mudança em `draw_io`/`sai2_writer`.

---

## 7. Gate de Verificação

```bash
# deve sair vazio após F0
grep -n "mask_tile_count = 0" Program/src/io/draw_io.cpp
# PruneEmptyTiles deve ter CHAMADOR após F5a (def + decl = 2, por isso o filtro)
grep -rn "PruneEmptyTiles()" Program/src | grep -v "sparse_grid"
# alvo: >= 1 linha acima
# blend não deve dividir por out_a após migração (se ocorrer)
grep -n "/ out_a" Program/src/render/blend_modes.hpp
```

Métricas obrigatórias:
1. Canvas 8000×8000 vazio → RSS delta ≈ 0.
2. Pintar 100 tiles, apagar tudo → RSS volta ao patamar inicial (medido).
3. Salvar documento com máscara → reabrir → máscara presente (após corrigir).
4. `.sai2` com Multiply → salvar → aviso (ou dado preservado, após melhorar writer).

---

## 8. Sinal de que está errado

- Conversão de formato de cor em mais de um lugar.
- Memória que cresce durante a sessão sem pintar mais.
- Arquivo salvo que abre com metadados diferentes do original.
- Alguém "resolve" a máscara removendo o flag em vez de gravar a máscara.
