// Copiar uma camada e encerrar: a cópia guardada é liberada depois de quase tudo no processo, e isso
// não pode derrubá-lo. O que se confere é o código de saída, por isso processo próprio.
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/layers/layer_clipboard.hpp"
#include <QApplication>
#include <cassert>
#include <iostream>

using namespace Draw;

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    constexpr int kSide = 512;   // poucos ladrilhos: a queda aparecia nas folhas pequenas
    Canvas canvas(kSide, kSide, 300.0);
    for (int y = 0; y < kSide; y += 8) {
        for (int x = 0; x < kSide; x += 8) {
            canvas.ActiveLayer()->Grid().SetPixel(x, y, Color32(9, 9, 9, 255));
        }
    }
    assert(LayerClipboard::Copy(canvas));
    std::cout << "OK\n";
    return 0;
}
