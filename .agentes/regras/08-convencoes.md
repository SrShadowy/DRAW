# Convenções de Código

Módulo de [`AGENTS.md`](../AGENTS.md). Leia ao escrever código novo, mensagens de erro ou logs.

---

## 1. Estilo

- Siga **estritamente** o estilo, a nomenclatura e os padrões do código ao redor, mesmo que você
  preferisse outro. Consistência supera preferência pessoal.
- Formatação só com o formatter do projeto (`clang-format`, `prettier`, `gofmt`, `rustfmt`, …).
  Nunca reformate manualmente nem misture reformatação com mudança de lógica.
- Identificadores de código em inglês; comentários e documentação no idioma do projeto.
- Nome diz o que é, não como é feito. Evite abreviação obscura e prefixo de tipo (`strName`).
- **Número com semântica tem nome**: todo valor numérico com significado de domínio (fatores de
  conversão angular, constantes matemáticas como $\pi$, timeouts, dimensões base) deve ser declarado
  como constante nomeada (`constexpr`, `inline constexpr`, `enum class`).
  - O destino é o cabeçalho **do próprio domínio**: `brush_params.hpp` para pincel, `tile.hpp` para
    geometria de tile, `canvas.hpp` para viewport. `core/base/types.hpp` recebe só primitiva compartilhada
    entre camadas — ele é incluído por 29 arquivos e tocar nele recompila 54 alvos.
  - Proibido repetir o mesmo literal em pontos diferentes: se apareceu duas vezes com a mesma
    semântica, é constante.
  - **Não proibido**: `0.0`, `1.0`, `0.5` como identidade/meio aritmético, índices e inicializadores
    óbvios. O gate G7 conta literais fracionários por camada e exige **não-crescimento**, não zero —
    o passivo herdado é 1469.
- **Evitar condensação que prejudique a leitura**: cláusulas de guarda extremamente curtas
  (ex.: `if (!sel.HasSelection()) return;`) podem ficar em uma linha; o proibido é compactar
  funções médias ou maiores, comprimir condições compostas longas, juntar instruções/declarações na
  mesma linha, remover quebras lógicas ou manter **números mágicos** sem constante nomeada
  (ver [`02-organizacao.md`](02-organizacao.md)). Priorize sempre **refatoração modular**
  (extração de classes/handlers) à compactação artificial. Fora do estouro de teto ou refatoração
  pedida, vale o menor diff de [`01-filosofia.md`](01-filosofia.md) §2.

---

## 2. Comentários

- Comentário explica **por quê**, não **o quê**.
- Código que precisa de comentário para ser entendido deve ser reescrito.
- Comentário desatualizado é pior que ausente: ao mudar comportamento, atualize ou remova.
- Marcações de dívida têm formato fixo: `// shortcut: <limite>, <quando atualizar>`.

---

## 3. Erros

Toda mensagem de erro deve conter:

1. **o que** falhou (operação, não "erro genérico");
2. **o contexto** (valor, path, id, código de retorno);
3. **a ação esperada** (o que o usuário/dev deve fazer).

Nunca engula erro: sem `catch` vazio, sem retorno de sucesso falso, sem `|| true` em check.

---

## 4. Logs

- Enxuto por padrão; verbosidade apenas sob flag explícita.
- Nível correto: `error` para falha que impede operação, `warn` para degradação, `info` para marco,
  `debug` para detalhe. Não use `error` para fluxo normal.
- Sem segredo, token, senha ou dado pessoal em log — nem em `debug`.
- Log sem contexto é ruído: inclua o identificador da operação.

---

## 5. Testes

- Um arquivo de teste por unidade de comportamento; nome do teste diz **o que** é garantido.
- Teste não depende de relógio, rede, ordem de hash ou paralelismo sem fixar essas variáveis.
- Prefira teste que falha por motivo claro a teste "abrangente" que falha por qualquer coisa.
- Nunca escreva teste para provar que o código atual está certo; escreva para proteger o
  comportamento que precisa continuar valendo.

---

## 6. Documentação

- Atualize quando muda comportamento público, comando, variável de ambiente ou formato de saída.
- Documentação que descreve o passado ("antes era assim") é ruído — descreva o presente.
- Exemplo de código na doc precisa funcionar; exemplo errado é pior que nenhum.
