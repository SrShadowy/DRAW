# Política de Implementação Independente

O **DRAW** é um programa próprio de pintura digital, livre e multiplataforma. A inspiração de uso
é a leveza e a resposta de traço do Paint Tool SAI, mas o DRAW não é cópia nem derivado dele:
motor, interface, formato `.draw`, editor de pincéis e pintura em rede foram escritos neste
repositório.

## De onde vem o comportamento

**O projeto não usa o binário do Paint Tool SAI como referência.** Nenhuma funcionalidade, correção
ou ajuste é definido por análise do programa original. O que vale é:

| Fonte | Onde fica |
|---|---|
| Especificações do próprio projeto | [`specs/`](../specs/README.md) |
| Testes e imagens de referência do próprio DRAW | `Program/tests/` |
| Decisões de arquitetura e fases de trabalho | [`.agentes/`](../.agentes/AGENTS.md) |
| Formatos abertos e documentação pública de terceiros | citados em cada especificação |

**Histórico.** No início do projeto, a estrutura dos formatos de arquivo `.sai` e `.sai2` foi
levantada por análise do programa original e de arquivos gravados por ele, com um único fim:
permitir abrir e salvar esses arquivos (interoperabilidade). Esse levantamento está encerrado. O
resultado ficou registrado como descrição de formato em
[`specs/03_SAI2_BINARY_FORMAT.md`](../specs/03_SAI2_BINARY_FORMAT.md) e
[`specs/04_SAI1_LEGACY_FORMAT.md`](../specs/04_SAI1_LEGACY_FORMAT.md), e é só a partir dessas
especificações e dos testes do projeto que o suporte aos dois formatos é mantido.

## Regras

1. **Nada de código proprietário.** Código descompilado, assembly extraído, pseudocódigo de
   descompilador e binários proprietários não entram em código, especificações, testes nem pull
   requests.
2. **Nada de consultar binários.** Quando um comportamento não está especificado, a decisão é do
   projeto: escreve-se a especificação, o critério de aceite e o teste.
3. **Interoperabilidade.** O DRAW lê e grava `.sai2` e lê o `.sai` legado para que o artista não
   perca o trabalho que já tem. Esse suporte segue as especificações em `specs/`; leitura e escrita
   do `.sai2` têm teste de ida e volta.
4. **Implementação própria.** O código é escrito do zero em C++20 com Qt 6.
5. **Nomes e marcas.** "PaintTool SAI" é um produto da SYSTEMAX Software Development. O DRAW não
   tem vínculo com a SYSTEMAX; o nome aparece só para identificar os formatos de arquivo que o DRAW
   abre e a inspiração de uso.
