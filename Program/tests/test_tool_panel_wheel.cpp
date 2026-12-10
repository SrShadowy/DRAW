// F15 — a roda do mouse no painel de ferramentas nao pode alterar o pincel sem intencao.
//
// Regressao real (relato do usuario em 2026-12-04): "a Caneta G nao esta riscando".
// O estado salvo da Caneta tinha density = 0.00 — e densidade zero pinta zero pixels
// (prova no motor: padrao = 2060 px, density 0 = 0 px). A origem do zero:
// os QSlider do painel ficam dentro de um QScrollArea, e QAbstractSlider::wheelEvent
// consome a roda SEMPRE, com ou sem foco (qabstractslider.cpp do Qt). Rolar o painel
// com o cursor sobre um slider parava de rolar e passava a mexer no pincel em silencio.
//
// Garantia deste teste: com o slider sem foco, a roda NAO muda o valor (o painel rola);
// com foco, a roda continua ajustando (comportamento esperado depois de clicar nele).
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QSlider>
#include <QWheelEvent>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kNotches = 40;      // 40 * singleStep(3) = 120 > 100: zeraria a densidade
constexpr int kSliderCountBeforeDensity = 2;  // tamanho, tamanho minimo, densidade

QSlider* DensitySlider(ToolPanelWidget& panel) {
    const auto sliders = panel.findChildren<QSlider*>();
    return sliders.size() > kSliderCountBeforeDensity
        ? sliders[kSliderCountBeforeDensity]
        : nullptr;
}

void Wheel(QWidget& widget, int notches) {
    for (int i = 0; i < notches; ++i) {
        QWheelEvent ev(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, -120),
                       Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&widget, &ev);
        QApplication::processEvents();
    }
}

void TestWheelWithoutFocusDoesNotChangeBrush() {
    std::cout << "[Teste 1] Roda sobre slider sem foco nao altera a Densidade da Caneta..." << std::endl;
    ToolPanelWidget panel;
    panel.resize(320, 700);
    panel.show();
    QApplication::processEvents();
    panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();

    QSlider* density = DensitySlider(panel);
    assert(density != nullptr);
    density->clearFocus();
    QApplication::processEvents();
    assert(!density->hasFocus());

    const int before = density->value();
    const double params_before = panel.CurrentParams().density;
    assert(before > 0);

    Wheel(*density, kNotches);

    assert(density->value() == before && "roda sem foco mudou o slider (o painel deveria rolar)");
    assert(panel.CurrentParams().density == params_before);
}

void TestWheelWithFocusStillAdjusts() {
    std::cout << "[Teste 2] Com foco, a roda continua ajustando o slider..." << std::endl;
    ToolPanelWidget panel;
    panel.resize(320, 700);
    panel.show();
    QApplication::processEvents();
    panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();

    QSlider* density = DensitySlider(panel);
    assert(density != nullptr);
    density->setFocus(Qt::MouseFocusReason);
    QApplication::processEvents();
    assert(density->hasFocus());

    const int before = density->value();
    Wheel(*density, kNotches);
    assert(density->value() < before && "com foco a roda deveria ajustar o valor");
}

void TestWheelWithoutFocusScrollsPanel() {
    std::cout << "[Teste 3] Sem foco, a roda sobe para o painel (evento nao aceito)..." << std::endl;
    ToolPanelWidget panel;
    panel.resize(320, 240);   // curto de proposito: o conteudo do painel e maior
    panel.show();
    QApplication::processEvents();
    panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();

    QSlider* density = DensitySlider(panel);
    assert(density != nullptr);
    density->clearFocus();
    QApplication::processEvents();
    assert(!density->hasFocus());

    const int slider_before = density->value();
    QWheelEvent ev(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, -120),
                   Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(density, &ev);

    // Evento nao aceito = o Qt propaga para o pai (QScrollArea rola o painel). Eventos
    // sinteticos nao propagam, por isso a garantia aqui e o nao-aceite, nao o scroll.
    assert(!ev.isAccepted() && "o slider deveria ignorar a roda sem foco");
    assert(density->value() == slider_before);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestWheelWithoutFocusDoesNotChangeBrush();
    TestWheelWithFocusStillAdjusts();
    TestWheelWithoutFocusScrollsPanel();
    std::cout << "Todos os testes de roda do painel passaram." << std::endl;
    return 0;
}
