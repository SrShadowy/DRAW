#pragma once

// O acabamento dos menus que a folha de estilos não alcança: cantos de verdade redondos e o atalho
// discreto, alinhado à direita. Acompanha a troca de tema; no Soft Graphite o menu é o de sempre.

class QMenu;

namespace Draw {

// Este menu e os que abrem de dentro dele. Chamar de novo para o mesmo menu não faz nada.
void FinishMenu(QMenu& menu);

} // namespace Draw
