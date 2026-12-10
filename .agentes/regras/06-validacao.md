# Validação Proporcional ao Risco

Módulo de [`AGENTS.md`](../AGENTS.md). Leia ao escolher o que rodar antes de concluir.

O **quanto** rodar vem da classe da mudança ([`05-sem-regressao.md`](05-sem-regressao.md) §2);
a ordem e as camadas também. Este módulo detalha **o que** rodar por tipo de alteração.

---

## 1. Tabela por tipo de alteração

| Tipo de alteração | Validação mínima |
|---|---|
| Documentação / comentários | Links relativos válidos, precisão técnica, markdown consistente |
| Ferramentas, scripts, UI isolada | Build/lint do alvo + execução de um caso real |
| Código de biblioteca / lógica | Build + testes unitários do módulo afetado |
| Build, empacotamento, dependências | Build limpo do zero + execução do binário/artefato gerado |
| Comportamento em runtime / renderização / performance | Suíte de QA/smoke do projeto + verificação visual ou métrica objetiva |
| Configuração / infraestrutura | Aplicar em ambiente descartável + verificar estado final + caminho de rollback |
| Dados / migração | Backup + dry-run + migração + verificação de integridade |

---

## 2. Complementos

- Prefira **build incremental** durante o ciclo e **build limpo** antes de concluir tarefas de build.
- Em ambiente sem display/GPU, use o caminho headless declarado na Ficha e diga explicitamente que
  foi headless.
- Regressão de performance só existe com número antes/depois. Sem medição, não afirme ganho.
- **Suíte que não existe é lacuna a declarar**, não a ignorar. Sem comando de teste na Ficha,
  escreva: `Not verified: projeto sem suíte automatizada; validei o caminho X manualmente`.

---

## 3. O que conta como "verificado"

| Alegação | Precisa de |
|---|---|
| "Compila" | saída do build, sem erro |
| "Passa nos testes" | comando + contagem (ex.: 42 passed, 0 failed) |
| "Não quebrou nada" | baseline + suíte do módulo + sistema |
| "Ficou mais rápido" | número antes/depois, mesmo cenário |
| "Visualmente correto" | screenshot/estado esperado vs. obtido |
| "Funciona no meu ambiente" | não é verificação — diga o ambiente exato |

---

## 4. Anti-padrões

- Rodar só o teste que você escreveu e declarar suíte verde.
- Reexecutar até passar sem investigar (ver `05-sem-regressao.md` §5).
- Testar depois de escrever o relatório.
- "Testei mentalmente" / "deve funcionar".
- Desabilitar teste para destravar a entrega.
