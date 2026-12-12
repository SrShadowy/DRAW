# 12 — Seleção e transformação

- **Seleção**: retângulo, laço e varinha mágica; também selecionar tudo e inverter.
- A varinha detecta por padrão em **todas as camadas visíveis**; o painel da varinha permite
  escolher **camada atual** ou **camadas de referência**. A seleção vale para o documento inteiro;
  a pintura continua indo só para a camada ativa.
- `Shift` soma à seleção e `Ctrl` subtrai.
- **Expandir/Encolher** (Propriedades [Seleção]): cresce/encolhe a borda em 1–64 px, com
  **Arredondar Canto.** Retângulo com canto reto muda só a caixa; com canto redondo vira máscara
  redonda. Laço/varinha usam elemento quadrado (reto) ou disco (redondo). Encolher trata a borda do
  canvas como fora da seleção. O passo entra no histórico.
- Selecionar, inverter, desmarcar e expandir/encolher são passos do histórico (`Ctrl+Z`/`Ctrl+Y`).
  Mover, transformar, recortar e redimensionar devolvem a seleção junto com os pixels no mesmo passo.
- A pintura respeita a seleção: fora dela nada muda.
- **Transformação livre** (`Ctrl+T`): mover, escalar, girar, inclinar, distorcer e espelhar, com
  confirmação ou cancelamento. Os pixels originais ficam guardados até o fim, para o borrão de
  reamostragem não se acumular.
