# Tradução da interface

O texto em português escrito no código (ou na tela do Designer) é a **chave**. Ao abrir, o programa lê
o idioma das Preferências e instala a tradução; texto sem tradução aparece em português.

| Peça | O que é |
|---|---|
| `draw_en.ts` | a lista português → inglês, em texto. É o arquivo que se edita (à mão ou no Qt Linguist) |
| `draw_en.qm` | a mesma lista compilada, embutida no programa pelo `draw_resources.qrc`. Nunca editar |
| `scripts/update_translations.sh` | junta os textos novos no `.ts`, gera o `.qm` e diz quantos faltam |
| `src/ui/common/app_language.cpp` | instala a tradução ao abrir (chamado pelo `main.cpp`, antes da janela) |
| `UiTranslation` (teste) | falha se faltar tradução, se o `.qm` estiver velho, se um menu repetir a tecla de acesso ou se a janela, as Preferências ou os diálogos mostrarem português com o inglês ligado |

Os dois arquivos vão para o git: assim compilar o DRAW não exige as ferramentas de tradução do Qt.

## Texto novo

1. Escreva em português:
   - tela do Designer: nada a fazer. Folha de estilo e texto que não se traduz: desmarcar "translatable";
   - classe com `Q_OBJECT`: `tr("Texto")`;
   - fora dela: `UiText::tr("Texto")` (`src/ui/common/ui_text.hpp`);
   - tabela estática: `QT_TRANSLATE_NOOP("Draw::UiText", "Texto")` na tabela e `UiText::tr(...)` ao mostrar;
   - na sala (`src/net`): `NetText::tr("Texto")`;
   - no motor (sem Qt, `src/core/base/ui_text_mark.hpp`): `DRAW_UI_TEXT("Draw::UiText", "Texto")` e
     `UiText::FromEngine(...)` ao mostrar; mensagem pronta (erro de leitura) ou nome de camada nova,
     `TranslateUiText("Draw::UiText", "Texto")`.
2. Rode `Program/scripts/update_translations.sh`.
3. Procure `type="unfinished"` no `.ts`, escreva o inglês e apague esse atributo.
4. Rode o script de novo e recompile.

Texto que vira **dado** (passo do histórico, categoria e tag de pincel) fica em português no dado:
traduzir só ao mostrar. Exceção: o nome de camada, pasta ou documento novo nasce no idioma de quem
criou e não muda mais. Folha de estilo e nome de objeto não levam `tr`.

**Mesmo texto, sentidos diferentes** ("Recorte" é a ferramenta e o recorte da camada): segundo
argumento, `UiText::tr("Recorte", "camada")`. Cada um vira uma entrada no `.ts`.

Valor no meio da frase é `%1` com `.arg(...)`, nunca pedaços somados: a ordem muda entre línguas.

**Nunca compare com texto de tela** (`title == "Sem título"`): traduzido, deixa de bater. Guarde o
estado num campo.

## Textos do próprio Qt

"Cancelar", o campo de atalho e a janela de escolher arquivo ou cor vêm do Qt, em inglês. O português
deles está em `qt_pt.ts` (tirado da tradução oficial do Qt, só com o que o DRAW mostra). Esse arquivo se
edita à mão: a fonte é o texto em inglês do Qt, e o script só gera o `qt_pt.qm`.

## Outra língua

Um `draw_xx.ts` novo no script e no `.qrc`, um valor em `UiLanguage` (`user_settings_language_io.hpp`),
o arquivo em `app_language.cpp` e o nome na lista das Preferências.
