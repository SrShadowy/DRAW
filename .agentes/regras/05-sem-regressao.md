# Implementação sem Regressão

Módulo de [`AGENTS.md`](../AGENTS.md). **Leia sempre que for editar código.** É o núcleo do pacote.

Regressão não se evita com cuidado, evita-se com **mecanismo**: linha de base medida, superfície de
mudança conhecida, passos pequenos e reversíveis, verificação em camadas. O que está aqui são
gates, não recomendações.

---

## 1. Linha de base (antes de tocar em qualquer arquivo)

- Rode build e testes relevantes **antes** da primeira edição e guarde o resultado.
- **Se a base já está vermelha, registre quais falhas são pré-existentes.** Sem isso você não
  distingue a sua regressão da sujeira antiga — e vai caçar um bug que já existia.
- Para comportamento observável (saída, tela, latência, arquivo gerado), capture o "antes":
  arquivo de saída, screenshot, número medido. Comparação sem referência é opinião.
- Registre os **comandos exatos**. Baseline não reproduzível não vale nada.

---

## 2. Superfície de mudança (o que sua edição pode quebrar)

Antes de editar, responda — duas linhas bastam, mas responda:

- **Quem chama** o símbolo? Todos os chamadores, inclusive indiretos.
- **Qual contrato** ele cumpre? Assinatura, semântica, ownership de memória, códigos de erro/exit,
  ordem dos efeitos, formato de saída/arquivo/log, valores padrão, timing, thread-safety.

### Classificação obrigatória

| Classe | Exemplo | Gate mínimo |
|---|---|---|
| **1. Interna** — sem efeito observável | renomear variável local, extrair função | build + teste do módulo |
| **2. Aditiva** — só acrescenta | novo parâmetro opcional, nova função | build + teste da rota nova + suíte do módulo |
| **3. Comportamental** | corrige lógica, muda default, muda performance | baseline antes/depois + teste do caso + suíte |
| **4. Quebra de contrato** | muda assinatura, formato, código de erro, semântica | **pedido explícito do usuário** + migração + todos os chamadores atualizados |

- **Na dúvida entre duas classes, assuma a mais alta** e cumpra o gate dela. Subestimar classe é a
  forma mais comum de "não sabia que ia quebrar".
- Classe 4 sem aprovação explícita é proibida. Se você "precisa" quebrar o contrato, o escopo está
  errado — ou falta uma pergunta ao usuário.
- Prefira a classe mais baixa que resolve: classe 1 que resolve é melhor que classe 4 elegante.

---

## 3. Regras de edição

- **Edite no ponto único**: mude onde o comportamento é decidido, não nos N chamadores. Se a mesma
  lógica está copiada em vários lugares, corrija a origem — sem aproveitar para unificar o resto.
- **Preserve o observável por padrão**: mesmos defaults, mesma ordem de efeitos, mesmos códigos de
  erro, mesmo formato de saída/arquivo, mesmas mensagens de log relevantes, mesmo exit code. Mudar
  qualquer um destes é classe 3/4 e precisa ser declarado no relatório.
- **Um passo, uma verificação**: cada edição compila e passa antes da próxima. Nunca empilhe três
  mudanças não verificadas para "testar tudo junto" — quando falhar, você não saberá qual foi.
- **Não conserte de passagem**: bug não relacionado encontrado no caminho → **reporte**. Corrigi-lo
  no mesmo diff adiciona risco não verificado ao que foi pedido.
- **Nunca afrouxe verificação existente** para ficar verde: remover assert, alargar tolerância,
  marcar teste como `skip`, adicionar `|| true`. Isso *é* a regressão, só que silenciosa.
- **Separe dados de lógica**: migração, schema, seed ou reindexação em passo próprio, com caminho
  de volta — nunca misturado com mudança de comportamento.
- **Determinismo**: teste que depende de relógio, rede, ordem de hash, locale ou paralelismo
  precisa fixar essas variáveis. Senão a "regressão" é do teste, e você persegue fantasma.
- **Guarda temporária só com prazo**: flag/shortcut para desviar de comportamento arriscado precisa
  de `// shortcut: <limite>, <quando remover>`. Guarda sem plano de remoção é dívida.

---

## 4. Verificação em três camadas

Sempre as três, nesta ordem — a de cima é a que pega o que você não pensou:

1. **Alvo** — execute exatamente o caminho alterado (teste específico, comando específico, caso manual).
2. **Módulo** — suíte do módulo/pacote tocado.
3. **Sistema** — build limpo do alvo + suíte completa da Ficha do Projeto + smoke do artefato/binário.

Comparações obrigatórias quando aplicável: saída antes/depois (golden/snapshot/diff) e performance
antes/depois com mesmo cenário, mesma máquina e mesma carga.

Rodar só a camada 1 e chamar de "verificado" é o erro mais comum e o mais caro.

---

## 5. Se algo quebrar

1. **Pare.** Não "conserte por cima" com mais diff — isso transforma um bug em três.
2. **Confirme que é novo**: rode a mesma checagem na base (stash do seu diff, ou `git bisect`).
3. **Se é novo** → reverta o passo, isole a causa, reaplique em pedaço menor.
4. **Se é pré-existente** → reporte em `Not verified`/`Limitations`. Nunca absorva em silêncio.
5. Falha intermitente é bug até prova em contrário. Não é "flaky" por decreto.

---

## 6. Reversibilidade

- Saiba como desfazer **antes** de começar: diff pequeno, etapas separadas, patch revertível.
- Operação irreversível (migração destrutiva, remoção de arquivo, reescrita de histórico) exige
  backup e pedido explícito — e nunca é misturada com mudança de lógica.
- Comandos destrutivos de git seguem proibidos: ver [`07-seguranca.md`](07-seguranca.md).

---

## 7. Checklist de não-regressão

- [ ] Baseline registrado antes da primeira edição (incluindo falhas pré-existentes).
- [ ] Classe da mudança declarada (1–4) e gate correspondente cumprido.
- [ ] Todos os chamadores do símbolo alterado revisados.
- [ ] Nenhum observável alterado sem declaração (defaults, ordem, exit code, formato, log).
- [ ] Nenhuma verificação existente afrouxada ou desabilitada.
- [ ] Camadas alvo → módulo → sistema executadas, com resultado objetivo.
- [ ] Antes/depois comparável (golden/diff/métrica) quando o comportamento é observável.
- [ ] Bug não relacionado encontrado no caminho foi **reportado**, não corrigido de passagem.
