# SPEC-002: Arquitetura de Memória e Ladrilhos Esparsos (Sparse Tile Grid)

## 1. Visão Geral
Telas de até $100.000 \times 100.000$ pixels com dezenas de camadas, sem gastar gigabytes de RAM, graças aos **ladrilhos esparsos (Sparse Tile Grid)**.

---

## 2. Dimensões do Tile
- **Tamanho do Ladrilho**: $256 \times 256$ pixels.
- **Formato de Cor**: 32-bit RGBA (8 bits por canal, não-premultiplicado para mistura, premultiplicado para composição GPU).
- **Pegada de Memória por Ladrilho**:
  $$256 \times 256 \times 4\text{ bytes} = 262.144\text{ bytes} = 256\text{ KB} = 0x40000\text{ bytes}$$

---

## 3. Indexação e Chave Esparsa
Para uma coordenada de canvas $(X, Y)$ em pixels:
$$\text{TileX} = \lfloor X / 256 \rfloor$$
$$\text{TileY} = \lfloor Y / 256 \rfloor$$
$$\text{PixelX} = X \pmod{256}$$
$$\text{PixelY} = Y \pmod{256}$$

A chave espacial de 64 bits para indexação $O(1)$ sem colisões é:
$$\text{TileKey} = ((\text{uint64\_t})(\text{TileX}) \ll 32) \mid (\text{uint64\_t})(\text{TileY} \ \& \ \text{0xFFFFFFFF})$$

---

## 4. Alocação Sob Demanda (Copy-On-Write)
1. **Ladrilhos Vazios (Transparent Nil-Tile)**:
   - Camadas recém-criadas consomem **0 bytes** de pixels físicos. Ladrilhos vazios apontam para um ponteiro nulo compartilhado.
2. **Primeiro Carimbo (First Stamp)**:
   - Apenas os ladrilhos interceptados pela caixa delimitadora (Bounding Box) do traço do pincel são alocados.
3. **Descarte e Compactação**:
   - Se uma operação de borracha limpa completamente um ladrilho (todos os pixels com $\alpha = 0$), o bloco é desalocado e retornado ao pool de memória.

---

## 5. Transformação de Viewport (Pan, Zoom e Rotação)
A rotação e o zoom são aplicados na vista, sem re-rasterizar as camadas.
A matriz de transformação afim 2D do Canvas para a Tela:
$$M = T(\text{PanX}, \text{PanY}) \times R(\theta) \times S(\text{Zoom}) \times T(-\text{CenterX}, -\text{CenterY})$$

A transformação inversa $M^{-1}$ mapeia eventos da caneta $(X_{screen}, Y_{screen})$ diretamente para coordenadas fracionárias de canvas $(X_{canvas}, Y_{canvas})$.
