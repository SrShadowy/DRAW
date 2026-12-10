# SPEC-001: Formulação Matemática do Estabilizador e Interpolação de Traço

## 1. Visão Geral
O estabilizador dá ao traço uma sensação orgânica, com resposta previsível e sem tremidas. Ele funciona em duas fases:
1. **Filtro Inercial Ponderado (Weighted Inertial Filter)**
2. **Interpolação Geométrica por Splines de Hermite com parametrização por Comprimento de Arco**

---

## 2. Fase 1: Filtro Inercial Ponderado

Dado um fluxo de entrada de pacotes de caneta $P_i = (x_i, y_i, p_i, t_i)$, onde $p_i \in [0, 1]$ é a pressão normalizada:

### Nível de Estabilização $S \in \{0, 1, \dots, 15, S_1, \dots, S_7\}$:
Definimos um índice numérico de suavização $k \in [0, 22]$ correspondente a cada nível.

O fator de amortecimento $\alpha(k)$ é definido por:
$$\alpha(k) = \frac{1}{1 + 0.18 \times k^{1.35}}$$

Para cada nova coordenada bruta $P_{raw}$, a posição filtrada $P_{filt}$ é atualizada iterativamente:
$$P_{filt}[t] = P_{filt}[t-1] + \alpha(k) \times (P_{raw}[t] - P_{filt}[t-1])$$

A pressão é filtrada com um amortecimento suave adicional para evitar saltos de espessura:
$$p_{filt}[t] = p_{filt}[t-1] + \beta(k) \times (p_{raw}[t] - p_{filt}[t-1])$$
onde $\beta(k) = \min(1.0, 1.5 \times \alpha(k))$.

---

## 3. Fase 2: Interpolação por Spline Cúbica de Hermite

Para transformar pontos discretos em curvas contínuas perfeitas no canvas:
Dados 4 pontos filtrados consecutivos $P_0, P_1, P_2, P_3$, calculamos as tangentes nos pontos centrais $P_1$ e $P_2$:

$$M_1 = \frac{P_2 - P_0}{2}$$
$$M_2 = \frac{P_3 - P_1}{2}$$

A curva entre $P_1$ e $P_2$ para $u \in [0, 1]$ é dada pelos polinômios base de Hermite:
$$H_0(u) = 2u^3 - 3u^2 + 1$$
$$H_1(u) = u^3 - 2u^2 + u$$
$$H_2(u) = -2u^3 + 3u^2$$
$$H_3(u) = u^3 - u^2$$

$$C(u) = H_0(u)P_1 + H_1(u)M_1 + H_2(u)P_2 + H_3(u)M_2$$

---

## 4. Passo de Carimbo (Brush Stamping Step)

O carimbo de ponta de pincel (Dab) deve ser espaçado por uma fração do diâmetro dinâmico atual $d = d_{max} \times p_{filt}$:
$$\Delta s = d \times \text{SpacingRatio}$$
(tipicamente $\text{SpacingRatio} \in [0.05, 0.20]$).

A amostragem de $u$ é feita pelo comprimento de arco aproximado $\|\frac{dC}{du}\| \Delta u = \Delta s$.
