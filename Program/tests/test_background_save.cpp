// Gravação em segundo plano (BackgroundSave): quem pede não espera o disco, a ordem é a dos pedidos,
// duas gravações nunca rodam juntas, a que ainda esperava a vez dá lugar à mais nova do mesmo
// arquivo, uma que falha não derruba as outras, e fechar grava o que faltava.
#include "../src/io/background_save.hpp"

#include <atomic>
#include <cassert>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace Draw;

int main(int, char**) {
    std::vector<std::string> done;   // só a fila escreve; lido depois de Wait
    std::atomic<int> running{0};
    const auto save = [&](std::string what) {
        return [&done, &running, what = std::move(what)]() {
            assert(running.fetch_add(1) == 0);
            done.push_back(what);
            running.fetch_sub(1);
        };
    };
    {
        BackgroundSave queue;
        queue.Wait();   // fila vazia não prende
        std::promise<void> disk;   // o "disco" só responde quando o teste deixar
        std::promise<void> started;
        queue.Post("layout", [&, answer = disk.get_future().share()]() {
            started.set_value();
            answer.wait();
            done.push_back("layout 1");
        });
        started.get_future().wait();   // chegou aqui com o disco parado: Post não esperou
        queue.Post("layout", save("layout 2"));   // a que já começou não é trocada
        queue.Post("perfis", save("perfis 1"));
        queue.Post("layout", save("layout 3"));   // toma o lugar da 2, que esperava
        queue.Post("quebra", []() { throw std::runtime_error("sem espaço"); });
        queue.Post("cores", save("cores 1"));
        disk.set_value();
        queue.Wait();
        assert((done == std::vector<std::string>{"layout 1", "layout 3", "perfis 1", "cores 1"}));

        queue.Post("cores", save("cores 2"));   // depois de esvaziar, a fila volta a andar
        queue.Wait();
        assert(done.back() == "cores 2");
        queue.Post("cores", save("cores 3"));
    }
    assert(done.back() == "cores 3");   // fechar não perde a última
    std::cout << "BackgroundSave: OK\n";
    return 0;
}
