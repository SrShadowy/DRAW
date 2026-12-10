// F29 — janela de referencia: imagem flutuante, zoom/giro e conta-gotas.
// Nao ha Canvas envolvido: abrir/fechar a janela nao pode mudar camadas, historico ou exportacao.
#include "../src/core/types.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include <QApplication>
#include <QColor>
#include <QImage>
#include <QPointF>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

void TestReferenceWindow() {
    std::cout << "[1] imagem sintetica: zoom/giro e conta-gotas na posicao certa..." << std::endl;
    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();   // o layout do .ui precisa aplicar a geometria
    assert(!window.HasImage());

    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    image.setPixelColor(2, 2, QColor(12, 200, 90, 255));
    window.SetImage(image);
    assert(window.HasImage());
    assert(window.Zoom() == 1.0);
    assert(window.RotationDegrees() == 0.0);

    bool picked = false;
    Color32 got;
    QObject::connect(&window, &reference_window::colorPicked, &window,
                     [&picked, &got](Color32 c) { picked = true; got = c; });

    // Imagem 4x4 centralizada na area de imagem: o centro do pixel (2,2) fica meio pixel
    // a direita e meio pixel abaixo do centro dessa area (zoom 1, sem rotacao).
    const QRect area = window.ImageArea();
    const QPointF center(static_cast<double>(area.width()) * 0.5,
                         static_cast<double>(area.height()) * 0.5);
    window.PickColorAt(center + QPointF(0.5, 0.5));
    assert(picked);
    assert(got == Color32(12, 200, 90, 255));

    // Fora da imagem nao emite cor (o estado anterior permanece).
    picked = false;
    window.PickColorAt(QPointF(0, 0));
    assert(!picked);

    window.SetZoom(100.0);
    assert(window.Zoom() == reference_window::kMaxZoom);
    window.SetZoom(0.001);
    assert(window.Zoom() == reference_window::kMinZoom);
    window.SetZoom(1.0);
    window.SetRotationDegrees(370.0);
    assert(std::abs(window.RotationDegrees() - 10.0) < 1e-9);
    window.SetPickMode(true);
    assert(window.IsPickMode());

    bool closed = false;
    QObject::connect(&window, &reference_window::windowClosed, &window, [&closed]() { closed = true; });
    window.close();
    assert(closed);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestReferenceWindow();
    std::cout << "[PASS] ReferenceImage: all 1 checks passed." << std::endl;
    return 0;
}
