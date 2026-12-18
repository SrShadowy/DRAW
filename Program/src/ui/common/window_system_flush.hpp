#pragma once

namespace Draw {

// Entrega ao servidor gráfico o que o Qt já desenhou e ainda guarda para enviar. Serve a quem
// repinta no meio de um trabalho longo, sem voltar ao laço de eventos (o traço pesado).
// No Wayland o Qt só envia os quadros quando volta ao laço de eventos ou quando ficam faltando
// buffers (medido com Qt 6.12 e KWin 6.8: de 10 repinturas seguidas, o compositor recebeu as 4
// primeiras juntas, 400 ms depois da primeira); com este envio, recebe cada uma na hora. X11 e
// Windows já enviam ao repintar: lá esta função não faz nada. Não atende evento nenhum.
void FlushWindowSystem();

} // namespace Draw
