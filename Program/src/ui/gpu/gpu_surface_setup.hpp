#pragma once

namespace Draw::Gpu {

// F64b: o canvas como superfície da placa (canvas_gpu_surface.hpp) precisa que os contextos de OpenGL
// do programa dividam texturas, e o Qt só aceita esse pedido ANTES do QApplication. Lê a preferência
// "Desenhar a tela pela placa de vídeo" (e a placa escolhida) direto do arquivo e faz o pedido só se
// ela estiver ligada: para os demais usuários nenhum contexto é criado ao abrir.
//
// Chamar uma vez, no começo do main. Ligar a opção com o programa aberto continua funcionando, pelo
// caminho que traz a vista de volta para a memória; a superfície entra no próximo início.
void PrepareSurfaceBeforeApplication(int argc, char** argv);

// O pedido em si, sem olhar preferência (para teste e sonda). Também antes do QApplication.
void RequestSharedContexts();

} // namespace Draw::Gpu
