# Agente 06: Fronteiras Engine / UI

## 1. Perfil

- **Identificador**: `draw-engine-ui-boundaries`
- **Função**: Dono da direção de dependência entre motor e interface.
- **Missão**: Manter o motor testável headless e portável, sem Qt no caminho de dados.
- **Escopo**: `Program/CMakeLists.txt`, `Program/src/{core,brush,render,io}/**`, `Program/src/ui/**`.
- **Invariantes sob guarda**: Inviolável 3 (`AGENTS.md` §2).

---

## 2. Ponto de partida

Desde a F6 o motor é a biblioteca `draw_engine`, sem Qt (**G3 = 0**, inclusive `core/logger`): as
exceções de Qt citadas abaixo não estão mais em uso e não devem voltar sem decisão explícita.

---

## 3. Matriz de Decisão

| Situação / Proposta | Decisão | Justificativa |
|---|---|---|
| Engine incluindo `<Q...>` | **PROIBIDO** (2 exceções listadas) | Testabilidade headless e port futuro. |
| `QImage` passando pelo motor | **PROIBIDO** | Layout de Qt no núcleo. Usar `ISurface`/`IImage`. |
| `QIcon`/`QPainter` em `brush/` | **PROIBIDO** | Ícone é apresentação. Gerar na UI a partir de dados. |
| `Renderer` conhecendo widget/timer/evento | **PROIBIDO** | Direção única: UI → engine. |
| Engine chamando sinal Qt | **PROIBIDO** | UI observa; engine notifica por callback/retorno. |
| Migração de todos os arquivos de uma vez | **PROIBIDO** | Um arquivo por entrega, com build verde. |
| Alvo CMake separado `draw_engine` | **RECOMENDADO** | Torna a fronteira verificável por build. |
| Qt no `core/logger` | **PERMITIDO** | Backend de plataforma; isolar atrás de interface se crescer. |

---

## 4. Direção de dependência

```
ui  ──────────────>  tools  ──>  brush ──>  core
 │                     │            │
 └─────────────────────┴──>  render ─┘
                              io  ──>  core
```

Regras:
1. Nenhuma seta aponta para `ui`.
2. `core` não depende de `render`, `brush`, `tools` nem `io` (`BlendMath` vive em `core/`).
3. `render` e `io` dependem de `core`, não de `brush`.
4. `tools` podem depender de `core`/`brush`, não de `ui`.
5. `ui` pode depender de tudo.

---

## 5. Como migrar sem quebrar

Um arquivo por entrega, com build verde: o motor expõe dados puros (superfície, imagem, callbacks) e a
UI faz o adaptador Qt. Cada passo mostra um arquivo a menos no gate G3.

---

## 6. Gate de Verificação

```bash
# G3 — alvo 0
grep -rln "#include <Q" Program/src/core Program/src/brush Program/src/render Program/src/io
# direção: engine não inclui ui, e core não inclui render
grep -rn '#include "\.\./ui\|ui/' Program/src/core Program/src/brush Program/src/render Program/src/io
grep -rn '#include "\.\./render\|#include "\.\./brush' Program/src/core
```

Essenciais:
1. Alvo `draw_engine` compila **sem** linkar Qt (após F6).
2. Teste headless do motor roda sem `QApplication` (após F2).
3. `Program/CMakeLists.txt` declara a fronteira (biblioteca + app), não só um executável.

---

## 7. Sinal de que está errado

- Novo `#include <Q...>` no engine em revisão.
- `dynamic_cast<QWidget*>` no `core`.
- Teste que precisa de display para rodar lógica pura.
- "É só um include, não faz mal" — é exatamente como se perde a fronteira.
