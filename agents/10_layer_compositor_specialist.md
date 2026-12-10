# 10 — Camadas e mesclagem

- **Tipos**: raster, Linework (vetorial) e pasta.
- **Por camada**: opacidade, modo de mesclagem, visibilidade, bloqueio, travar transparência, grupo
  de recorte, camada de referência (para o balde), cor da camada e etiqueta de cor.
- Mudar opacidade ou modo só recompõe a imagem; os pixels da camada não são tocados.
- Com a transparência travada, a pintura muda a cor, mas não o alfa.
- O modelo e o compositor suportam **máscara de camada**; não há hoje edição de máscara na
  interface.
- **Modos de mesclagem** (`BlendMode` em `core/layer.hpp`): Normal, Multiplicar, Tela, Sobrepor,
  Luminosidade (adição), Sombra, Cor, Limiar 1 bit, Escurecer, Clarear, Subexposição de cor,
  Superexposição de cor, Luz direta, Luz suave e Diferença. As fórmulas estão em
  `core/blend_modes.hpp`.
