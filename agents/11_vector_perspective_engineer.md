# 11 — Linework (traço vetorial)

Na camada Linework, o traço continua editável depois de desenhado.

- Cada traço é uma lista de **nós** com posição, pressão (0 a 2), espessura e cor.
- A curva passa pelos nós (Catmull-Rom) ou os liga por retas.
- **Ferramentas**: caneta, curva, linha, editar nós, pressão, espessura, cor e borracha.
- Os pixels da camada são gerados a partir do modelo; ferramentas raster não pintam nela.
- O `.draw` guarda o modelo vetorial; o `.sai2` recebe só os pixels.

Réguas e grades de perspectiva ainda não existem no DRAW.
