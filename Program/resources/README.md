# Recursos embutidos

Arquivos compilados dentro do programa pelo `draw_resources.qrc` (Qt Resource System), para a
interface não depender do que está instalado no sistema.

| Recurso | Origem | Licença |
|---|---|---|
| `fonts/NotoSans-Regular.ttf`, `fonts/NotoSans-Bold.ttf` | Noto Sans do projeto [notofonts/latin-greek-cyrillic](https://github.com/notofonts/latin-greek-cyrillic), copiada sem modificação do pacote `noto-fonts` 2026.11.01 | SIL OFL 1.1 ([`fonts/OFL.txt`](fonts/OFL.txt)) |

A fonte é carregada por `InstallAppAppearance()` (`src/ui/common/app_appearance.cpp`) e entra na lista
`ui_font_family` do tema depois das fontes nativas (`Segoe UI`, `SF Pro Text`): quem tem a fonte do
sistema continua com ela; Wine e sistemas sem essas fontes usam a embutida.

**Atualizar a fonte**: troque os `.ttf` pelos da versão nova (mesmos nomes) e recompile.
**Acrescentar um recurso**: ponha o arquivo aqui, liste no `draw_resources.qrc` e nesta tabela.
