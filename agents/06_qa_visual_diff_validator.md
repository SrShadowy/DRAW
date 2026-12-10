# 06 — Testes de fidelidade

A referência visual é o próprio DRAW: o que já foi aprovado não pode mudar sem querer.

- **Replay de traços** (`Program/tests/golden/`): sessões gravadas são refeitas e comparadas com as
  imagens de referência.
- **Determinismo**: o motor não depende de relógio nem da ordem de threads.
- **Regenerar uma referência** exige explicar a causa e medir o antes e o depois.
- **Desempenho**: sem número antes e depois, não existe "mais rápido".

Como rodar os testes: [`AGENTS.md`](../AGENTS.md) e
[`docs/MODULES_AND_TESTING.md`](../docs/MODULES_AND_TESTING.md).
