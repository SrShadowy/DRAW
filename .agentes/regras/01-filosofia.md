# Filosofia e Prioridades

Módulo de [`AGENTS.md`](../AGENTS.md). Leia no começo de qualquer tarefa.

---

## 1. Ordem de Prioridade

Quando duas regras conflitarem, decide o item de cima:

1. **Corretude** — nunca quebrar comportamento funcional existente.
2. **Código que não é seu** — herdado, vendorizado e gerado não são reescritos por conveniência.
3. **Simplicidade** — o menor diff completo que resolve o problema.
4. **Modularidade** — um assunto por arquivo, responsabilidade única.
5. **Limites de tamanho** — ver [`03-modularidade.md`](03-modularidade.md).

---

## 2. Menor Alteração Completa ("Lazy Senior Dev")

- Implemente **a menor alteração que resolve 100% do problema real**. Não a mais elegante, não a
  mais completa "para o futuro".
- **Proibido** sem demanda imediata e explícita: abstrações especulativas, factories, camadas
  intermediárias, wrappers, flags de configuração, interfaces com uma única implementação,
  generalização de um caso só.
- **Proibido** refatorar código não relacionado à tarefa. Não reformate, não reordene, não renomeie
  "de passagem".
- Se a solução simples tem custo aceitável e documentado, **prefira-a** à solução complexa e
  correta "em teoria".
- Se o diff cresceu, o escopo cresceu: volte e corte.

---

## 3. Atalhos e Dívida

- Todo atalho com limite conhecido é declarado no próprio código:
  ```c
  // shortcut: <limite concreto>, <quando atualizar>
  ```
- Atalho sem prazo de remoção é dívida; dívida não declarada é bug futuro.
- Melhoria fora do escopo não vira código: vira **nota** em `Limitations` ou issue.

---

## 4. Medição e Assumibilidade

- Antes de otimizar: **meça**. Otimização especulativa é proibida.
- Nunca bloqueie render loop, UI thread ou event loop; mova trabalho para fora do caminho crítico.
- Ganho só existe com número antes/depois, mesma máquina e mesmo cenário.
- Não invente requisitos. Ambiguidade real → **pergunte**; ambiguidade resolvível lendo o código →
  leia o código.
