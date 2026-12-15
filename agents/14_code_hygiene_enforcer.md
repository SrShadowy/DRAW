# 14 — Higiene do código

Resumo; as regras que valem estão em [`.agentes/regras/`](../.agentes/regras/) e os gates em
[`.agentes/AGENTS.md`](../.agentes/AGENTS.md) §4.

- Arquivo-fonte: até 300 linhas é o ideal; acima de 400, divida por responsabilidade.
- Refatore, não condense: não esprema código para caber no limite.
- Número com significado vira constante nomeada, no cabeçalho do próprio domínio.
- Erros usam `Draw::Status` (`core/base/types.hpp`); evite `try/catch` e fallbacks silenciosos ou lentos.
- Nada de `GetTile`/`GetPixel` ou busca em mapa dentro do laço de pixels.
- Fora disso, vale o menor diff que resolve a tarefa.
