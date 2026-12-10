# 15 — Dedo (smudge): contrato de comportamento

## 1. O que faz

Vale para `BrushPaintMode::Smudge` (`ToolId::Smudge`). O dedo **pega a tinta sob a ponta e a
arrasta**. A tinta carregada vai se **diluindo**: no vazio degrada até ficar transparente; sobre outra
cor se **mistura aos poucos**. Sem tinta própria (ver o fim desta ficha), ignora a cor ativa. Não
suaviza simetricamente (isso é o Blur).

Referências de algoritmo (só leitura, sem cópia de código): GIMP `app/paint/gimpsmudge.c` e
libmypaint `mypaint-brush.c`. As constantes são decisão do DRAW.

---

## 2. Modelo

A ponta carrega um **patch** (`SmudgeAccumulator`) do tamanho do maior dab do traço, em RGBA
**pré-multiplicado**, ancorado na posição do dab. A cada dab:

0. **Sub-passo** — um passo maior que `kSmudgeMaxStepPx` (2 px) é dividido em sub-dabs. Com passo
   largo (pincel grande × spacing), cada dab deixava uma cópia-fantasma das bordas arrastadas:
   faixas verticais, uma por dab (rev. 3, relatado pelo usuário).
1. **Absorver** — `acc = persistence·acc + (1 − persistence)·I` **por dab**, onde `I` são os pixels
   sob o patch **antes** de qualquer escrita do dab. No primeiro dab, `acc = I`. (Normalizar isto
   por distância foi testado e rejeitado: o patch para de escorregar e arrasta sem misturar.)
2. **Depositar** — para cada pixel do dab: `dst = lerp(dst, acc, a × falloff)` em espaço
   pré-multiplicado, **incluindo alfa**, com `a = 1 − (1 − dab_alpha)^(passo / L)` e
   `L = diâmetro × kSmudgeReferenceStep`: o depósito vale por distância, então o canvas "atrasa" em
   relação ao patch e o rastro degrada suave, igual em qualquer tamanho de sub-passo.

Consequências (todas emergem do modelo, sem constante ad hoc):
- No vazio, `I` é transparente → a quantidade de tinta cai a cada dab → **degradê até transparente**.
- Sobre outra cor, `I` traz essa cor → a tinta converge para ela → **mistura progressiva**.
- O patch se desloca com a ponta e "escorrega" `(1 − persistence)` de cada passo: o alcance é
  ~ `tamanho / (1 − persistence)`, **independente do spacing**, e as estruturas sob a ponta são
  arrastadas como estrias (não apenas uma cor média).

## 3. Matriz de Decisão

| Situação | Decisão | Justificativa |
|---|---|---|
| **Tinta** | Patch RGBA pré-multiplicado carregado pela ponta | Pré-multiplicar faz o transparente diluir a quantidade sem puxar a cor para preto. |
| **Leitura** | `I` lido **antes** da escrita do dab; ponteiros de tile resolvidos uma vez (`SmudgeTileView`) | Inviolável 4; leitura estável dentro do dab. |
| **`persistence`** | Fração do patch retida **por dab** | 0 = não arrasta (só repõe o que está embaixo); 1 = arrasta indefinidamente. |
| **Pixel transparente** | Recebe tinta (alfa sobe) | Espalhar para o vazio é o comportamento pedido. |
| **Alfa de destino** | Misturado com o alfa da tinta | Tinta diluída deixa o destino mais transparente (degradê). |
| **Alfa travado** (`lock_alpha`) | Só a cor muda, ponderada pelo alfa da tinta | Respeita a trava de transparência da camada. |
| **Fora do canvas** | Amostra a borda mais próxima | Não "puxa vazio" de fora da imagem. |
| **Cor ativa** | Ignorada (salvo tinta própria) | O dedo não pinta cor nova por padrão. |
| **Determinismo** | Sem relógio; processamento sequencial por tile | I8 / F2: replay byte a byte. |

---

## 4. Contrato Observável (`Program/tests/test_smudge_direction.cpp`)

Canvas 400×200: `x < 200` vermelho `(220,20,20)`; `x ≥ 200` azul `(20,20,220)` **ou vazio**.
Traço Smudge de `(150,100)` a `(300,100)`, `size = 40`, `persistence = 0.7`, pressão 1.0.

| Cenário | Esperado |
|---|---|
| Vermelho → azul | `x190` vermelho intacto; `x220` vermelho; vermelho decrescente em 220→240→260→280; `x260`/`x280` mistura real (`r>40` e `b>40`); `x300` azul (`b>180`); tudo opaco. |
| Vermelho → vazio | `x220` coberto (`a>100`) e vermelho; alfa decrescente em 220→240→260→280; `x300` quase transparente (`a<20`); `x330` intocado (`a=0`). |
| Tamanho | `front(10) ≤ front(40) ≤ front(100)` e `front(40) > 200`. |
| Persistência | `front(0.9) > front(0.2)`. |
| Blur | Não arrasta vermelho (`x210`, `x220` azuis). |
| Sem faixas | Pincel 240, spacing 0.08, pers 0.9, para o vazio: queda de alfa > 150 e variação total (blocos de 8 px) < 1,15 × queda. |

`test_brush_pipeline.cpp`: todo pixel alterado pelo dedo fica dentro do alcance do traço.

---

## 5. Ações Proibidas

- Misturar a tinta lendo `dst` já escrito **neste** dab.
- `GetPixel`/`GetTile` dentro do laço de pixel.
- Usar relógio de parede, ordem de `unordered_map` ou paralelismo que afete o resultado (I8).
- Regenerar golden sem declarar a spec e o antes/depois medido (inviolável 5).
- Usar a cor ativa do pincel no resultado do dedo quando `smudge_paint` for zero.

---

## 6. Gate de Verificação

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug -R "SmudgeDirection|BrushPipeline|GoldenReplay" --output-on-failure
```

## Mistura de cor e tinta própria (2026-12-09)

- **Mistura** (`BrushParams::mix_mode`, também nos pincéis de pintura): *Normal* (sRGB, o modelo acima), *Perceptual* (raiz cúbica
  de LMS, equivalente a OKLab) e *Pigmento* (média geométrica de reflectância em 6 faixas,
  `brush/color_mix.cpp`). Azul + amarelo meio a meio: Normal (128,145,100), Pigmento (66,158,90).
- **Tinta própria** (`smudge_paint`): fração da cor ativa reposta na ponta por comprimento de
  referência; maior que zero, o traço começa carregado.
- Normal sem tinta própria continua no `SmudgeAccumulator` (golden byte a byte). Os demais casos usam
  `SmudgeMixPatch` (`brush/smudge_mix.cpp`).
- Preset **Óleo Real**: pigmento, tinta própria 16%, ponta `builtin:bristle` e textura
  `builtin:canvas` geradas por código.
