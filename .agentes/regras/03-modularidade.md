# Modularidade, Tamanho e Responsabilidade

Módulo de [`AGENTS.md`](../AGENTS.md). Leia quando arquivo/função estiver crescendo, ou na dúvida
sobre dividir.

---

## 1. Limites

| Elemento | Meta ideal | Limite de revisão | Ação obrigatória |
|---|---|---|---|
| Arquivo fonte | ≤ 300 linhas | 300–400 | > 400: dividir por responsabilidade |
| Função | 20–40 linhas | > 40 | > 50: avaliar decomposição |
| Parâmetros | ≤ 5 | 6–7 | > 7: agrupar em struct de contexto |
| Aninhamento | ≤ 3 níveis | 4 | > 4: `early return` / extrair função |

**Exceção**: código herdado, vendorizado ou gerado fica fora dos limites. Não quebre um arquivo de
upstream só para caber no contador. O limite vale para código que **você** escreve.

Documentação pode passar de 400 linhas se for coesa sobre um único assunto.

---

## 2. Como dividir

- Divida por **responsabilidade clara**, nunca por contagem de linhas.
- Fragmentação artificial (arquivos de 20 linhas que só chamam uns aos outros) é tão ruim quanto
  arquivo de 2000 linhas. O critério é: existe um assunto? então é um arquivo.
- Um arquivo = um assunto. O nome deve dizer o assunto sem abrir o conteúdo.
- Prefira `early return` a aninhamento profundo; prefira dados explícitos a múltiplas flags booleanas.

### Proibição de Condensação Artificial de Código

- **Refatorar sempre, condensar nunca**: Atingir o teto de linhas é um sinal arquitetural de que o módulo
  acumulou responsabilidades demais. A resposta exigida é **refatoração real** (extrair classes, helpers,
  handlers ou submódulos especializados).
- **Proibido "code golfing"**: cláusulas de guarda extremamente curtas (ex.: `if (!sel.HasSelection()) return;`)
  são aceitas; o proibido é compactar funções médias ou maiores, comprimir condições longas ou blocos
  multi-instrução em uma linha, juntar instruções na mesma linha, remover linhas em branco que separam
  blocos lógicos ou usar **números mágicos** sem constante nomeada (ver [`02-organizacao.md`](02-organizacao.md)).
- Legibilidade e clareza estrutural superam métricas numéricas cegas.
- **Escopo**: isto vale **quando o teto está em risco ou foi estourado**. Não é licença para refatorar
  código adjacente que a tarefa não pediu — esse caso continua regido por
  [`01-filosofia.md`](01-filosofia.md) §2 (menor alteração completa; proibido refatorar "de passagem").

---

## 3. Sinais de que algo está errado

| Sintoma | Provável causa |
|---|---|
| Função com 8 parâmetros | falta um struct de contexto ou a função faz mais de uma coisa |
| Arquivo com "utils", "helpers", "common" no nome | falta um assunto definido — é gaveta |
| Ninguém consegue descrever o arquivo em uma frase | mistura de assuntos |
| Você está editando 6 arquivos para mudar uma mensagem | abstração no lugar errado |
| Cada nova feature toca todos os arquivos do módulo | acoplamento por conveniência |

---

## 4. Testes também são código

- Mesmo teto de tamanho e mesma regra de responsabilidade.
- Um arquivo de teste por unidade de comportamento; nomes que dizem **o que** é garantido.
- Teste frágil e acoplado à implementação não é cobertura, é manutenção.
