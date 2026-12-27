# Temas e o arquivo `draw.theme`

Nenhum widget fixa cores ou medidas no próprio código: tudo vem de um
[`ThemeSpec`](../Program/src/ui/theme/theme_spec.hpp). Você pode mudar o tema pelo editor em
**Preferências** ou editando o `draw.theme` à mão.

## Como o código está dividido (`Program/src/ui/theme/`)

| Parte | Arquivos |
|---|---|
| Dados | `theme_colors.hpp` (59 cores), `theme_metrics.hpp` (129 medidas e fontes), `theme_spec.hpp`, `theme_presets.cpp` (padrão `SoftGraphite`) |
| Fachada | `theme.hpp`: tema ativo, geração do QSS e aplicação nas janelas |
| Estilo geral | `fields/`: um par `.hpp`/`.cpp` por grupo de widgets (janela, menu, dock, botão...) |
| Telas próprias | `project/`: estilos de painéis e diálogos do DRAW |
| Arquivo `.theme` | `theme_storage`, `theme_schema_validation` e os codecs de cores e medidas |

O tema vive só na camada `ui`; o motor não sabe que ele existe.

## Onde fica o arquivo

O `draw.theme` fica ao lado do executável, para ser fácil de achar, editar e levar junto num pacote
portátil (o estado de janelas e pincéis fica à parte, em `AppDataLocation`). É JSON, e não INI,
porque o `QSettings` ignora erros em silêncio e o parser JSON diz a linha e a coluna.

Se ali não dá para gravar (dentro do AppImage, ou numa pasta protegida do sistema), ele fica em
`AppDataLocation` (no Linux, `~/.local/share/DRAW/draw.theme`). Um `draw.theme` que já esteja ao lado
do executável continua valendo até o usuário gravar o dele.

Na abertura com interface (os modos `--bench`, `--profile` e `--replay` não tocam nele):

- **Não existe:** o DRAW cria um com o tema padrão completo, com gravação atômica.
- **É válido:** é carregado antes de a janela nascer.
- **Tem erro:** nada é aplicado, o tema padrão continua, o erro vai para o log (`F12`) e um aviso
  mostra o arquivo e o campo com problema.

## Formato

O arquivo possui três objetos opcionais na raiz (`meta`, `colors`, `metrics`):

```json
{
    "meta": {
        "format": "draw-theme",
        "version": 1
    },
    "colors": {
        "brand": {
            "primary": "#8297A5",
            "secondary": "#A855F7"
        },
        "surface": {
            "window": "#202124",
            "overlay_rgba": "rgba(32, 33, 36, 232)"
        }
    },
    "metrics": {
        "typography": {
            "ui_font_family": "'Segoe UI', 'SF Pro Text', sans-serif",
            "base_font_px": 11,
            "body_line_height": 1.4
        },
        "button": {
            "pad_v_px": 4,
            "pad_h_px": 8
        }
    }
}
```

- **Arquivo completo gerado no primeiro boot:** inclui todas as 59 cores e 129 métricas em JSON indentado.
- **Edições parciais são válidas:** um arquivo enxuto contendo apenas os campos alterados (por exemplo, só `colors.brand.primary` e `metrics.button.pad_h_px`) herda os demais valores do tema base (`SoftGraphite` por padrão).

## Validação (tudo ou nada)

O parser opera de forma **transacional** em uma cópia isolada (`ThemeSpec candidate = base_spec`). Qualquer falha em qualquer etapa cancela a carga imediatamente:

1. **Integridade de arquivo:** o caminho deve apontar para um arquivo regular existente, não vazio e com no máximo `256 KiB` (`kMaxThemeFileBytes`).
2. **Sintaxe JSON:** erros de vírgula sobrando, chave sem aspas, falta de chave/colchete ou token inválido retornam `error_line` e `error_column` em base 1 via `ComputeLineColumn`.
3. **Versão e formato (`meta`):** se `meta` estiver presente, `meta.format` deve ser `"draw-theme"` e `meta.version` deve ser exatamente o inteiro `1`.
4. **Proibição de chaves desconhecidas (`RejectUnknownKeys` / `RejectUnknownKeyList`):** qualquer seção ou nome de campo inexistente (por exemplo `"primry"` por erro de digitação) é rejeitado com mensagem explícita, impedindo que alterações do usuário falhem em silêncio.
5. **Tipagem rigorosa:**
   - Cores e nomes de fontes exigem string JSON.
   - Métricas exigem número JSON finito (`std::isfinite`); strings numéricas como `"12"` e booleanos são rejeitados.
   - Métricas inteiras exigem número inteiro exato (`std::trunc(v) == v`), rejeitando valores fracionários como `12.5`.
6. **Validação de formato de cor (`IsValidThemeColor`):**
   - Aceita `#RGB`, `#RRGGBB`, `#AARRGGBB`, `#RRRRGGGGBBBB`, `rgb(r, g, b)` (`0..255`), `rgba(r, g, b, a)` (`r,g,b` em `0..255`; `a` inteiro `0..255` ou decimal `0..1`) e `"transparent"`.
   - Rejeita espaços nas pontas, canais fora de `0..255`, letras inválidas no hex ou nomes arbitrários.
7. **Proteção contra quebra/injeção QSS (`HasDisallowedQssChars`):**
   - Strings de cor e de família de fonte proíbem `;`, `{`, `}`, `\r`, `\n` e `\0`, têm limite de `256` caracteres (`kMaxThemeStringLength`), e famílias tipográficas não podem ser vazias.
8. **Limites de domínio declarados em [`theme_storage.hpp`](../Program/src/ui/theme/theme_storage.hpp):**
   - Fontes em pixel (`kMinThemeFontPx` .. `kMaxThemeFontPx`): `6 .. 72`
   - Margens assinadas de slider (`kMinThemeSignedMarginPx` .. `kMaxThemeSignedMarginPx`): `-32 .. 32`
   - Espaçamentos, paddings, bordas inteiras e raios (`0 .. kMaxThemeSpacingPx`): `0 .. 128`
   - Dimensões positivas de botões, ícones, células e barras (`1 .. kMaxThemeDimensionPx`): `1 .. 512`
   - Pontos de fonte de preset (`kMinThemePresetFontPt` .. `kMaxThemePresetFontPt`): `4 .. 48`
   - Altura de linha (`kMinThemeLineHeight` .. `kMaxThemeLineHeight`): `0.5 .. 4`
   - Borda ativa (`kMinThemeBorderPx` .. `kMaxThemeBorderPx`): `0 .. 12`

## No código

```cpp
Draw::ThemeSpec updated = Draw::Theme::Active();
updated.colors.brand.primary = QStringLiteral("#4F9DF8");
Draw::Theme::SetActive(updated);
Draw::Theme::ApplyToOpenApplication();
Draw::ThemeStorage::SaveActiveToFile();
```

Veja [`theme.hpp`](../Program/src/ui/theme/theme.hpp) e
[`theme_storage.hpp`](../Program/src/ui/theme/theme_storage.hpp) para o restante da API.

## Testes

[`test_theme.cpp`](../Program/tests/test_theme.cpp) cobre o preset, a mudança em tempo de execução,
a criação do arquivo, a ida e volta e a rejeição de arquivos inválidos, sempre em pasta temporária.

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug -R Theme --output-on-failure
```
