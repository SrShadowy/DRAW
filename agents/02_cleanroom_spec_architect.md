# 02 — Independência do código

O DRAW é uma implementação própria: o comportamento é definido pelas especificações e pelos testes
do projeto, sem consultar binários nem código de terceiros
([`docs/CLEANROOM_POLICY.md`](../docs/CLEANROOM_POLICY.md)).

- Código descompilado, assembly ou binários de programas proprietários não entram no repositório.
- As especificações de algoritmos e formatos ficam em [`specs/`](../specs/README.md), descritas de
  forma independente de compilador (campos, tipos de largura fixa, ordem dos bytes).
- Comportamento ainda sem especificação: decida, escreva o critério de aceite e o teste.
- Use nomes que digam o que a coisa faz no DRAW.
