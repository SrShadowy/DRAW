# Organização do Código (condicional ao regime)

Módulo de [`AGENTS.md`](../AGENTS.md). Leia quando for criar arquivo/módulo ou tocar código herdado.

Aplique **metade** deste documento, conforme o regime da Ficha do Projeto.

Na dúvida: existe um upstream que você não controla e do qual quer receber merges? Então é **B**.
Caso contrário, é **A**.

---

## Regime A — projeto próprio (padrão)

Sem diretório de exílio, sem marcadores, sem ledger. Só bom senso:

- O código vive onde o projeto **já** organiza código. Siga a estrutura existente; não crie uma
  árvore paralela "customizada" só por causa deste documento.
- Módulo novo entra no diretório de mesmo nível/assunto dos vizinhos, com nome que descreve o
  assunto sem abrir o conteúdo.
- Código **gerado por ferramenta nunca é editado à mão**: ajuste o gerador e regenere.
- Refactor é permitido **quando é o objetivo da tarefa**, nunca de passagem.
- Bibliotecas de terceiros são tratadas como caixa-preta: configure/envolva, não edite.

**Sinal de que você está no regime A:** `git remote -v` mostra só o seu repositório, e não existe
branch/rotina de sincronização com upstream.

---

## Regime B — fork sincronizado com upstream

Aqui existe custo real de merge, e as regras abaixo pagam por si.

- **Código novo** (integrações, plataforma, UI, ferramentas) vive no diretório designado ao código
  customizado — por padrão `extra/`, um assunto por subpasta (`core/`, `ui/`, `tools/`).
- **Código herdado** (upstream, vendorizado) só é tocado de forma **pontual e objetiva**.
- **Marcador de ponto de hook** (`// [extra]` ou o marcador do projeto):
  - 1 linha alterada → apenas essa linha leva o marcador.
  - Bloco de várias linhas → **só a primeira e a última** levam o marcador (nunca o meio).
  - Use **estritamente quando necessário**. Marcador redundante é defeito, não capricho.
- **Orçamento de hooks**: no máximo 1 `include` do cabeçalho de integração por arquivo herdado e
  ~3 linhas por ponto de hook. Exceções justificadas no ledger.
- Alterações estruturais no herdado vão para o **ledger** (`SHADOW_CHANGES.md`): arquivo, ponto de
  hook, motivo, data.

### Custo de merge é requisito de design

- Prefira um trampoline/shiv no diretório customizado a um patch espalhado pelo herdado.
- Prefira **envolver** a função a **reescrevê-la**.
- Se o patch herda conflito a cada release do upstream, a solução está errada — refaça no customizado.

---

## Mudança de regime

Se o fork virar projeto próprio (upstream abandonado, divergência permanente), mude a Ficha para
**A** e **pare** de exigir marcadores/ledger. Não desfaça o que já existe sem pedido explícito.

---

## Legibilidade, Compactação e Números Mágicos

- **Cláusulas de guarda muito curtas podem ficar em uma linha**: expressões triviais e diretas
  (como `if (!sel.HasSelection()) return;` ou `if (!ptr) return nullptr;`) não precisam ser
  expandidas quando mantêm a leitura linear e clara.
- **Proibido compactar o que prejudica a leitura**: não comprima funções médias ou maiores, não
  esprema condições compostas longas em uma linha só, não junte múltiplas instruções/declarações
  na mesma linha nem remova quebras lógicas apenas para reduzir a contagem de linhas. Se o módulo
  crescer demais, divida por responsabilidade (ver [`03-modularidade.md`](03-modularidade.md)).
- **Números mágicos fazem parte da proibição**: literais numéricos com semântica de domínio
  (limites, tolerâncias, pesos, fatores, intervalos, máscaras, valores sentinela, dimensões)
  devem ser declarados como constantes nomeadas (`constexpr` / `inline constexpr` / `enum class`)
  no cabeçalho ou bloco do próprio domínio (ver [`08-convencoes.md`](08-convencoes.md) §1 e
  [`AGENTS.md`](../AGENTS.md) §2.12). Apenas identidades/índices triviais (`0`, `1`, `0.0`,
  `1.0`, `0.5`) dispensam nomeação.

---

## Regra comum aos dois regimes

Nenhum dos dois autoriza ignorar o dono do código:

- Não apague arquivo original/legado sem ordem explícita — pode ser trabalho do usuário em andamento.
- Não "limpe" código morto aparente sem confirmar que é morto.
- Não mova arquivos de lugar só para agradar sua preferência de estrutura.
