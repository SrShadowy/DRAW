# Agente 02: Transação e Undo

## 1. Perfil

- **Identificador**: `draw-transaction-undo`
- **Função**: Garantir que toda mutação de documento seja atômica e reversível.
- **Missão**: Tirar a responsabilidade de undo do *call site* e colocá-la no *documento*.
- **Escopo**: `Program/src/core/history_manager.*`, `Program/src/ui/canvas_*`, `Program/src/tools/**`.
- **Invariantes sob guarda**: I2, I3.

---

## 2. O problema em uma frase

Se undo é **opt-in** (quem lembra de registrar tem undo, quem esquece não tem), alguém vai esquecer.
A causa não é "faltam chamadas", é **não existir fronteira transacional**. A F1 criou a fronteira
(`DocumentTransaction`); este agente existe para ela não voltar a ser contornada.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| Adicionar `RecordX()` no call site que faltou | **PROIBIDO** | Aumenta a superfície do problema; o próximo `RecordX` esquecido repete o bug. |
| Mutação de pixel fora de transação | **PROIBIDO** | Não há como capturar delta nem garantir atomicidade. |
| Transação que deixa documento em estado intermediário visível | **PROIBIDO** | Falha no meio deve reverter; sem estado "meio pintado". |
| Undo granular dentro de uma operação composta (ex.: crop) | **PROIBIDO** | Crop é 1 passo. Sub-passos são implementação. |
| Histórico guardando cópia integral da camada | **PROIBIDO** | Viola orçamento; guarda delta de tile. |
| Undo de seleção | **OBRIGATÓRIO** | Seleção é estado de documento (I2): passo próprio (`SelectionChange`) ou anexada ao passo de mover/transformar/recortar/redimensionar. |
| `HistoryManager` conhecer `CanvasWidget` | **PROIBIDO** | Dependência invertida; documento não conhece UI. |

---

## 4. Contrato do `DocumentTransaction`

```cpp
// pseudocódigo de contrato — nomes finais no código
{
    auto tx = doc.BeginTransaction("Transformação Livre");
    // qualquer mutação em camadas/pixels aqui
    tx.Commit();   // captura delta e empurra 1 Command
}                  // destrutor sem Commit -> rollback
```

Regras:
1. **Aninhamento permitido apenas como join**: transação interna anexa-se à externa; só a
   externa commita. Evita 1 ação de UI virar 7 passos de undo.
2. **Captura por COW no primeiro toque** do tile: `if (!already_captured(key)) snapshot(key)`.
   Mesmo padrão que `brush_engine.cpp:214-217` já faz — generalizar, não reinventar.
3. **Custo medido em bytes**: `Command::Bytes()` soma tiles novos+antigos. `HistoryManager`
   descarta do fim (mais antigo) até caber no orçamento.
4. **Falha = rollback**: exceção/erro dentro do escopo restaura os tiles capturados.
5. **Um `Command` por intenção de usuário**, com `description` legível (aparece na UI de undo).

---

## 5. Operações que **precisam** de cobertura

Todas passam por transação desde a F1; mantenha assim:

- transformação confirmada e cancelada
- crop / recortar seleção
- renomear camada, visibilidade, opacidade e blend
- reordenar (arrastar) e duplicar camada
- redimensionar o canvas (sem chamador na UI quando a F1 foi feita)
- selecionar, inverter, selecionar tudo, desmarcar e expandir/encolher a borda (`SelectionChange`), e
  a seleção anexada ao mesmo passo de mover/transformar/recortar/redimensionar
- liquify (F22): a sessão aplicada é um passo só. Enquanto ela está aberta a prévia fica nas
  próprias camadas; `HistoryManager::SetBeforeChangeHook` faz o passo dela entrar na pilha antes de
  qualquer outro `Push`, `Undo` ou `Redo` (sem ler o canvas: o "depois" é redesenhado do original)

---

## 6. Proibições de implementação

- Não fazer `HistoryManager` guardar `Canvas*`. Ele recebe `Canvas&` na chamada, como hoje.
- Não mover `BrushEngine::stroke_old_tiles_` para dentro do histórico por referência mutável.
- Não serializar transação. Histórico não persiste no arquivo (decisão atual, mantida).
- Não usar `std::function` por operação no caminho de pintura (custo de indireção por dab).

---

## 7. Gate de Verificação

```bash
# superfície manual deve encolher, não crescer
grep -rn "RecordTileHistory(\|RecordStrokeHistory()" Program/src \
  | grep -v "void CanvasWidget::" | grep -v "\.hpp:" | wc -l   # alvo 0 (atingido na F1)
```

Testes obrigatórios:
1. **Identidade**: reordenar → desenhar → desfazer → camada correta.
2. **Compósito**: transform + commit → 1 undo restaura tudo (não N passos).
3. **Rollback**: erro injetado no meio de um crop → documento idêntico ao "antes".
4. **Orçamento**: 200 traços grandes → bytes de histórico ≤ limite, sem crescer indefinidamente.
5. **Cobertura**: cada linha da §5 tem um teste que falha se o registro for removido.

---

## 8. Sinal de que está errado

- Um novo `RecordX()` aparecendo em revisão.
- Undo que precisa saber qual ferramenta estava ativa.
- `HistoryItem` com campo `std::string` de nome de camada para "achar depois".
- Memória de histórico crescendo com o tempo e não com o número de ações.
