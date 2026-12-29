// F43 — formatos do seletor de cor (anel e quadrado, quadrado, triângulo, esfera cromática) e os
// sliders debaixo da roda: geometria de ida e volta, mesma cor em todos os formatos, trocar de
// formato sem mexer na cor, preferência entre aberturas e o lugar dos sliders na janela real.
#include "../src/ui/color/color_lab.hpp"
#include "../src/ui/color/color_sliders_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QLineF>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QSlider>
#include <QStandardPaths>
#include <QTabWidget>
#include <QToolTip>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace Draw;
namespace Geo = Draw::ColorWheelGeometry;

namespace {

constexpr ColorWheelShape kAllShapes[] = {ColorWheelShape::RingSquare, ColorWheelShape::Square,
                                          ColorWheelShape::Triangle, ColorWheelShape::Disc};
// Duas larguras de painel: estreito (perto do mínimo do dock) e largo.
const QSize kPanelSizes[] = {QSize(180, 230), QSize(320, 360)};
const Color32 kTargets[] = {Color32(200, 80, 40, 255), Color32(30, 160, 220, 255), Color32(120, 200, 90, 255)};
// A posição do clique é exata (QPointF); sobra o arredondamento de matiz/saturação/valor em float e
// da conversão HSV → RGB em 8 bits.
constexpr int kChannelTolerance = 2;
constexpr double kGeometryTolerance = 1e-6;
constexpr int kGridSteps = 8;
constexpr int kTestWindowWidth = 900;
constexpr int kTestWindowHeight = 700;
// Teto dos sliders RGB; valor posto no R pelo teste.
constexpr int kChannelMax = 255;
constexpr int kRedAfter = 100;

Geo::Hsv ToHsv(Color32 c) {
    const QColor q(c.r, c.g, c.b);
    return Geo::Hsv{q.hsvHueF() * Geo::kFullTurnDeg, q.hsvSaturationF(), q.valueF()};
}

bool Near(Color32 a, Color32 b) {
    return std::abs(a.r - b.r) <= kChannelTolerance && std::abs(a.g - b.g) <= kChannelTolerance &&
           std::abs(a.b - b.b) <= kChannelTolerance && a.a == b.a;
}

void SendMouse(QWidget& w, QEvent::Type type, const QPointF& pos) {
    const Qt::MouseButtons held = (type == QEvent::MouseButtonRelease) ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButton button = (type == QEvent::MouseMove) ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, w.mapToGlobal(pos), button, held, Qt::NoModifier);
    QApplication::sendEvent(&w, &event);
}

void Click(QWidget& w, const QPointF& pos) {
    SendMouse(w, QEvent::MouseButtonPress, pos);
    SendMouse(w, QEvent::MouseButtonRelease, pos);
}

void TestTriangleGeometry() {
    std::cout << "[1] triangulo: vertices e ida e volta de saturacao/valor..." << std::endl;
    const Geo::Layout layout = Geo::ComputeLayout(QSizeF(kPanelSizes[1]), ColorWheelShape::Triangle);
    const Geo::Triangle& t = layout.triangle;
    assert(QLineF(Geo::TrianglePoint(t, 1, 1), t.hue).length() < kGeometryTolerance);
    assert(QLineF(Geo::TrianglePoint(t, 0, 1), t.white).length() < kGeometryTolerance);
    assert(QLineF(Geo::TrianglePoint(t, 1, 0), t.black).length() < kGeometryTolerance);
    assert(t.hue.x() > layout.center.x());                               // matiz à direita
    assert(t.white.y() < layout.center.y() && t.black.y() > layout.center.y());   // branco em cima

    for (int si = 0; si <= kGridSteps; ++si) {
        for (int vi = 1; vi <= kGridSteps; ++vi) {
            const double sat = static_cast<double>(si) / kGridSteps;
            const double val = static_cast<double>(vi) / kGridSteps;
            double out_sat = -1;
            double out_val = -1;
            Geo::TriangleSatVal(t, Geo::TrianglePoint(t, sat, val), 0, out_sat, out_val);
            assert(std::abs(out_sat - sat) < kGeometryTolerance);
            assert(std::abs(out_val - val) < kGeometryTolerance);
        }
    }
    // Fora do triângulo: o ponto é trazido para a borda, nunca sai da faixa.
    double sat = -1;
    double val = -1;
    Geo::TriangleSatVal(t, t.hue + QPointF(layout.wheel.width(), 0), 0, sat, val);
    assert(std::abs(sat - 1) < kGeometryTolerance && std::abs(val - 1) < kGeometryTolerance);
    // No preto a saturação não existe: fica a que foi passada.
    Geo::TriangleSatVal(t, t.black, 0.25, sat, val);
    assert(std::abs(val) < kGeometryTolerance && std::abs(sat - 0.25) < kGeometryTolerance);
}

void TestDiscAndBarGeometry() {
    std::cout << "[2] esfera cromatica e barra: ida e volta, borda e teto da matiz..." << std::endl;
    const Geo::Layout layout = Geo::ComputeLayout(QSizeF(kPanelSizes[0]), ColorWheelShape::Disc);
    assert(layout.disc_radius > 0 && !layout.side_bar.isEmpty());
    assert(layout.side_bar.left() > layout.disc_center.x() + layout.disc_radius);   // barra fora do disco
    for (int hi = 0; hi < kGridSteps; ++hi) {
        const double hue = Geo::kFullTurnDeg * hi / kGridSteps;
        const double sat = static_cast<double>(hi + 1) / kGridSteps;
        double out_hue = -1;
        double out_sat = -1;
        Geo::DiscHueSat(layout.disc_center, layout.disc_radius,
                        Geo::DiscPoint(layout.disc_center, layout.disc_radius, hue, sat), 0, out_hue, out_sat);
        assert(std::abs(out_hue - hue) < kGeometryTolerance);
        assert(std::abs(out_sat - sat) < kGeometryTolerance);
    }
    double hue = -1;
    double sat = -1;
    Geo::DiscHueSat(layout.disc_center, layout.disc_radius, layout.disc_center, 77, hue, sat);
    assert(hue == 77 && sat == 0);   // no centro a matiz não existe
    Geo::DiscHueSat(layout.disc_center, layout.disc_radius,
                    layout.disc_center + QPointF(layout.disc_radius * 3, 0), 0, hue, sat);
    assert(sat == 1);

    assert(Geo::BarFraction(layout.side_bar, layout.side_bar.topLeft() - QPointF(0, 50)) == 0);
    assert(Geo::BarFraction(layout.side_bar, layout.side_bar.bottomLeft() + QPointF(0, 50)) == 1);
    assert(static_cast<float>(Geo::HueFromFraction(1)) < static_cast<float>(Geo::kFullTurnDeg));
}

void TestShapeSwitchKeepsColor() {
    std::cout << "[3] trocar de formato nao muda a cor nem emite colorChanged..." << std::endl;
    ColorWheelWidget wheel;
    wheel.resize(kPanelSizes[1]);
    const Color32 color = kTargets[0];
    wheel.SetColor(color);
    int color_signals = 0;
    int shape_signals = 0;
    QObject::connect(&wheel, &ColorWheelWidget::colorChanged, [&](Color32) { ++color_signals; });
    QObject::connect(&wheel, &ColorWheelWidget::shapeChanged, [&](ColorWheelShape) { ++shape_signals; });

    assert(wheel.Shape() == kDefaultColorWheelShape);
    for (const ColorWheelShape shape : {ColorWheelShape::Triangle, ColorWheelShape::Disc,
                                        ColorWheelShape::Square, ColorWheelShape::RingSquare}) {
        wheel.SetShape(shape);
        (void)wheel.grab();   // pinta o formato: a imagem do triângulo e da esfera é montada aqui
        assert(wheel.Shape() == shape);
        assert(wheel.CurrentColor() == color && wheel.PrimaryColor() == color);
    }
    assert(color_signals == 0);
    assert(shape_signals == 4);
    wheel.SetShape(wheel.Shape());   // o mesmo formato não avisa de novo
    assert(shape_signals == 4);
}

// Escolhe `target` pelo mouse: primeiro a parte secundária (anel ou barra), depois a principal.
Color32 PickByMouse(ColorWheelWidget& wheel, Color32 target) {
    const Geo::Hsv hsv = ToHsv(target);
    const Geo::Layout layout = wheel.ShapeLayout();
    Click(wheel, Geo::SecondaryIndicator(layout, wheel.Shape(), hsv));
    Click(wheel, Geo::MainIndicator(layout, wheel.Shape(), hsv));
    return wheel.CurrentColor();
}

void TestSameColorInEveryShape() {
    std::cout << "[4] a mesma cor sai de todos os formatos, em duas larguras de painel..." << std::endl;
    for (const QSize& size : kPanelSizes) {
        for (const ColorWheelShape shape : kAllShapes) {
            ColorWheelWidget wheel;
            wheel.resize(size);
            wheel.SetShape(shape);
            Color32 last_emitted;
            QObject::connect(&wheel, &ColorWheelWidget::colorChanged, [&](Color32 c) { last_emitted = c; });
            for (const Color32 target : kTargets) {
                wheel.SetColor(Color32(10, 10, 10, 255));   // parte de outra cor
                const Color32 picked = PickByMouse(wheel, target);
                assert(Near(picked, target));
                assert(last_emitted == picked);
                assert(wheel.PrimaryColor() == picked);
            }
        }
    }
}

void TestDragOutsideClamps() {
    std::cout << "[5] arrastar para fora prende na borda do formato..." << std::endl;
    ColorWheelWidget wheel;
    wheel.resize(kPanelSizes[1]);
    wheel.SetColor(Color32(255, 0, 0, 255));

    wheel.SetShape(ColorWheelShape::Disc);
    Geo::Layout layout = wheel.ShapeLayout();
    SendMouse(wheel, QEvent::MouseButtonPress, layout.disc_center);
    assert(wheel.CurrentColor() == Color32(255, 255, 255, 255));   // centro = sem saturação
    SendMouse(wheel, QEvent::MouseMove, layout.disc_center + QPointF(layout.disc_radius * 4, 0));
    assert(wheel.CurrentColor() == Color32(255, 0, 0, 255));       // borda direita = vermelho puro
    SendMouse(wheel, QEvent::MouseButtonRelease, layout.disc_center);
    // Barra de valor da esfera: embaixo é preto.
    Click(wheel, QPointF(layout.side_bar.center().x(), layout.side_bar.bottom()));
    assert(wheel.CurrentColor() == Color32(0, 0, 0, 255));

    wheel.SetColor(Color32(255, 0, 0, 255));
    wheel.SetShape(ColorWheelShape::Triangle);
    layout = wheel.ShapeLayout();
    SendMouse(wheel, QEvent::MouseButtonPress, layout.center);
    SendMouse(wheel, QEvent::MouseMove, layout.triangle.white + QPointF(-layout.wheel.width(), -layout.wheel.width()));
    assert(wheel.CurrentColor() == Color32(255, 255, 255, 255));   // preso no vértice branco
    SendMouse(wheel, QEvent::MouseButtonRelease, layout.center);
    // Solto o botão, mover o ponteiro não muda mais a cor.
    SendMouse(wheel, QEvent::MouseMove, layout.triangle.black);
    assert(wheel.CurrentColor() == Color32(255, 255, 255, 255));
}

struct ColorDock {
    QTabWidget* tabs = nullptr;
    ColorWheelWidget* wheel = nullptr;
    ColorSlidersWidget* sliders = nullptr;
};

ColorDock FindColorDock(StartMain& window) {
    ColorDock dock;
    dock.tabs = window.findChild<QTabWidget*>("colorTabs");
    dock.wheel = window.findChild<ColorWheelWidget*>("colorWheel");
    dock.sliders = window.findChild<ColorSlidersWidget*>("colorSliders");
    assert(dock.tabs && dock.wheel && dock.sliders);
    return dock;
}

void TestSlidersBelowWheel() {
    std::cout << "[6] janela real: sliders na mesma aba, debaixo da roda..." << std::endl;
    StartMain window;
    window.SettingsStore().ResetToDefaults();
    window.resize(kTestWindowWidth, kTestWindowHeight);
    window.show();
    const ColorDock dock = FindColorDock(window);

    QWidget* page = dock.wheel->parentWidget();
    assert(dock.sliders->parentWidget() == page);
    assert(dock.tabs->indexOf(page) == 0);
    for (int i = 0; i < dock.tabs->count(); ++i) {
        assert(dock.tabs->tabText(i) != "Sliders");   // deixou de ser uma aba
    }
    dock.tabs->setCurrentWidget(page);
    QApplication::processEvents();
    assert(dock.sliders->isVisible() && dock.wheel->isVisible());
    assert(dock.sliders->geometry().top() >= dock.wheel->geometry().bottom());
    assert(dock.wheel->height() >= dock.wheel->minimumHeight());

    // A ligação entre os dois continua, nos dois sentidos. A cor de partida é escolhida aqui (a que
    // a janela herda do layout salvo pode ser cinza ou branca, em que mexer na matiz não muda nada).
    const Color32 picked = PickByMouse(*dock.wheel, kTargets[0]);
    QApplication::processEvents();
    assert(Near(picked, kTargets[0]));
    assert(dock.sliders->CurrentColor() == picked);

    QSlider* red = dock.sliders->findChild<QSlider*>("rgbRed");
    assert(red != nullptr && red->value() == picked.r);
    red->setValue(kRedAfter);
    QApplication::processEvents();
    assert(dock.wheel->CurrentColor() == Color32(kRedAfter, picked.g, picked.b, 255));
    assert(dock.wheel->CurrentColor() == dock.sliders->CurrentColor());
}

void TestShapeSurvivesRestart() {
    std::cout << "[7] o formato escolhido volta na proxima abertura..." << std::endl;
    {
        StartMain window;
        window.SettingsStore().ResetToDefaults();
        QApplication::processEvents();
        const ColorDock dock = FindColorDock(window);
        assert(dock.wheel->Shape() == kDefaultColorWheelShape);
        dock.wheel->SetShape(ColorWheelShape::Triangle);
        assert(window.SettingsStore().Settings().color_picker.wheel_shape == ColorWheelShape::Triangle);
    }
    StartMain window;
    const ColorDock dock = FindColorDock(window);
    assert(dock.wheel->Shape() == ColorWheelShape::Triangle);

    // "Restaurar padrões" devolve o formato de fábrica, na roda e no arquivo.
    window.SettingsStore().ResetToDefaults();
    QApplication::processEvents();
    assert(dock.wheel->Shape() == kDefaultColorWheelShape);
    assert(window.SettingsStore().Settings().color_picker.wheel_shape == kDefaultColorWheelShape);
}

// Sliders HSV: 0 = H (0–359), 1 = S, 2 = V (0–100), na ordem em que aparecem na aba.
struct HsvSliders {
    QSlider* h = nullptr;
    QSlider* s = nullptr;
    QSlider* v = nullptr;
};

HsvSliders FindHsvSliders(ColorSlidersWidget& widget) {
    const HsvSliders found{widget.findChild<QSlider*>("hsvHue"), widget.findChild<QSlider*>("hsvSaturation"),
                           widget.findChild<QSlider*>("hsvValue")};
    assert(found.h && found.s && found.v);
    return found;
}

void TestHueSliderHoldsOnGray() {
    std::cout << "[8] sliders H e S seguram a posicao em branco, cinza e preto..." << std::endl;
    ColorSlidersWidget widget;
    const HsvSliders hsv = FindHsvSliders(widget);
    int signals_seen = 0;
    QObject::connect(&widget, &ColorSlidersWidget::colorChanged, [&](Color32) { ++signals_seen; });

    // Branco não tem matiz: mexer no H não muda a cor, mas o slider fica onde a pessoa pôs.
    widget.SetColor(Color32(255, 255, 255, 255));
    hsv.h->setValue(200);
    assert(hsv.h->value() == 200);
    assert(widget.CurrentColor() == Color32(255, 255, 255, 255));
    // Subindo a saturação, a matiz escolhida aparece.
    hsv.s->setValue(100);
    assert(hsv.h->value() == 200 && hsv.s->value() == 100);
    const QColor expected = QColor::fromHsvF(200 / 360.0f, 1.0f, 1.0f);
    assert(widget.CurrentColor() == Color32(expected.red(), expected.green(), expected.blue(), 255));

    // Preto não tem matiz nem saturação: os dois sliders ficam.
    hsv.s->setValue(80);
    hsv.v->setValue(0);
    assert(widget.CurrentColor() == Color32(0, 0, 0, 255));
    assert(hsv.h->value() == 200 && hsv.s->value() == 80);
    hsv.h->setValue(120);
    assert(hsv.h->value() == 120 && hsv.s->value() == 80);

    // Cor que vem de fora (roda, paleta): com matiz, os sliders seguem; cinza, o H fica.
    widget.SetColor(Color32(255, 0, 0, 255));
    assert(hsv.h->value() == 0 && hsv.s->value() == 100 && hsv.v->value() == 100);
    hsv.h->setValue(240);
    widget.SetColor(Color32(128, 128, 128, 255));
    assert(hsv.h->value() == 240 && hsv.s->value() == 0);
    assert(signals_seen > 0);
}

// A barra de cada slider mostra a cor que a posição daria, e o clique leva o marcador até ela.
void TestBarsShowTheColorTheyGive() {
    std::cout << "[9] barras com cores: pontas certas, clique e arraste..." << std::endl;
    ColorSlidersWidget widget;
    widget.resize(kPanelSizes[1]);
    const Color32 start = kTargets[0];
    widget.SetColor(start);
    ColorBarSlider& red = *widget.findChild<ColorBarSlider*>("rgbRed");
    ColorBarSlider& green = *widget.findChild<ColorBarSlider*>("rgbGreen");
    assert(red.Stops().first().second == QColor(0, start.g, start.b));
    assert(red.Stops().last().second == QColor(kChannelMax, start.g, start.b));

    int signals_seen = 0;
    QObject::connect(&widget, &ColorSlidersWidget::colorChanged, [&](Color32) { ++signals_seen; });
    red.resize(kPanelSizes[0].width(), red.height());
    for (const int value : {0, kRedAfter, kChannelMax}) {
        Click(red, QPointF(red.XForValue(value), red.BarRect().center().y()));
        assert(red.value() == value && !red.isSliderDown());
        assert(widget.CurrentColor() == Color32(value, start.g, start.b, 255));
    }
    assert(signals_seen == 3);
    // As outras barras acompanham: o verde agora parte da cor com o vermelho novo.
    assert(green.Stops().first().second == QColor(kChannelMax, 0, start.b));

    // Arrastar para fora prende na ponta; sem o botão apertado, mover não muda nada.
    SendMouse(red, QEvent::MouseButtonPress, QPointF(red.XForValue(kRedAfter), 0));
    SendMouse(red, QEvent::MouseMove, QPointF(-red.width(), 0));
    assert(red.value() == 0);
    SendMouse(red, QEvent::MouseButtonRelease, QPointF(-red.width(), 0));
    SendMouse(red, QEvent::MouseMove, QPointF(red.XForValue(kRedAfter), 0));
    assert(red.value() == 0);

    // A saturação vai do cinza à cor cheia; a matiz mostra as cores puras até num cinza.
    ColorBarSlider& hue = *static_cast<ColorBarSlider*>(FindHsvSliders(widget).h);
    ColorBarSlider& saturation = *static_cast<ColorBarSlider*>(FindHsvSliders(widget).s);
    const QGradientStops pure = hue.Stops();
    widget.SetColor(Color32(128, 128, 128, 255));
    assert(hue.Stops() == pure && pure.first().second == pure.last().second);
    assert(saturation.Stops().first().second.saturation() == 0);
    assert(saturation.Stops().last().second.saturation() == kChannelMax);
}

// Aba LAB: números de referência (branco D50, os que o Photoshop mostra), ida e volta e os sliders.
void TestLabTab() {
    std::cout << "[10] LAB: referencia, ida e volta e sliders..." << std::endl;
    struct Reference {
        Color32 color;
        int l, a, b;
    };
    const Reference references[] = {{Color32(255, 0, 0, 255), 54, 81, 70},   {Color32(0, 255, 0, 255), 88, -79, 81},
                                    {Color32(0, 0, 255, 255), 30, 68, -112}, {Color32(255, 255, 255, 255), 100, 0, 0},
                                    {Color32(0, 0, 0, 255), 0, 0, 0},        {Color32(128, 128, 128, 255), 54, 0, 0}};
    ColorSlidersWidget widget;
    QSlider& l = *widget.findChild<QSlider*>("labLightness");
    QSlider& a = *widget.findChild<QSlider*>("labA");
    QSlider& b = *widget.findChild<QSlider*>("labB");
    for (const Reference& reference : references) {
        widget.SetColor(reference.color);
        assert(l.value() == reference.l && a.value() == reference.a && b.value() == reference.b);
        assert(widget.CurrentColor() == reference.color);   // mostrar em Lab não mexe na cor
    }
    constexpr int kChannelStep = 15;
    for (int red = 0; red <= kChannelMax; red += kChannelStep) {
        for (int green = 0; green <= kChannelMax; green += kChannelStep) {
            for (int blue = 0; blue <= kChannelMax; blue += kChannelStep) {
                const Color32 color(red, green, blue, 255);
                assert(ColorFromLab(LabFromColor(color)) == color);
            }
        }
    }

    // Mexer no Lab muda a cor e leva as outras abas junto.
    widget.SetColor(Color32(128, 128, 128, 255));
    int signals_seen = 0;
    QObject::connect(&widget, &ColorSlidersWidget::colorChanged, [&](Color32) { ++signals_seen; });
    a.setValue(40);
    const Color32 pinkish = widget.CurrentColor();
    assert(signals_seen == 1 && pinkish == ColorFromLab({54, 40, 0}) && pinkish.r > pinkish.g);
    assert(widget.findChild<QSlider*>("rgbRed")->value() == pinkish.r);
    assert(FindHsvSliders(widget).s->value() > 0);
    // Cor que a tela não mostra: a cor para na borda, o slider fica onde foi posto.
    b.setValue(b.minimum());
    l.setValue(l.maximum());
    assert(l.value() == l.maximum() && a.value() == 40 && b.value() == b.minimum());
    // O HSV também leva o Lab junto.
    FindHsvSliders(widget).v->setValue(0);
    assert(l.value() == 0 && a.value() == 0 && b.value() == 0);
}

// Abas CMYK e B/W: valores conhecidos, a tinta que fica no preto, o cinza e a altura do painel.
void TestCmykAndGrayTabs() {
    std::cout << "[11] CMYK e B/W: valores, preto, cinza e altura..." << std::endl;
    ColorSlidersWidget widget;
    QSlider& c = *widget.findChild<QSlider*>("cmykCyan");
    QSlider& m = *widget.findChild<QSlider*>("cmykMagenta");
    QSlider& y = *widget.findChild<QSlider*>("cmykYellow");
    QSlider& k = *widget.findChild<QSlider*>("cmykKey");
    QSlider& gray = *widget.findChild<QSlider*>("gray");
    const auto shows = [&](int cyan, int magenta, int yellow, int key) {
        return c.value() == cyan && m.value() == magenta && y.value() == yellow && k.value() == key;
    };
    widget.SetColor(Color32(255, 0, 0, 255));
    assert(shows(0, 100, 100, 0));
    assert(gray.value() == 76);   // a luminosidade do vermelho puro
    assert(widget.CurrentColor() == Color32(255, 0, 0, 255));   // mostrar não muda a cor
    widget.SetColor(Color32(0, 128, 128, 255));
    assert(shows(100, 0, 0, 50));
    widget.SetColor(Color32(0, 0, 0, 255));
    assert(shows(100, 0, 0, 100));   // preto: as tintas ficam onde estavam

    k.setValue(0);
    assert(widget.CurrentColor() == Color32(0, 255, 255, 255));
    c.setValue(50);
    m.setValue(50);
    y.setValue(50);
    assert(shows(50, 50, 50, 0));   // a mesma cor sairia só com K: os sliders não pulam para lá
    assert(widget.CurrentColor() == Color32(128, 128, 128, 255) && gray.value() == 128);

    widget.SetColor(kTargets[0]);
    gray.setValue(kRedAfter);
    assert(widget.CurrentColor() == Color32(kRedAfter, kRedAfter, kRedAfter, 255));
    assert(widget.findChild<QSlider*>("rgbRed")->value() == kRedAfter && c.value() == 0);

    // Só a aba CMYK (quatro linhas) pede mais altura; nas outras a roda não perde espaço.
    auto& tabs = *widget.findChild<QTabWidget*>();
    const auto height_of = [&](const QString& name) {
        for (int i = 0; i < tabs.count(); ++i) {
            if (tabs.tabText(i) == name) {
                tabs.setCurrentIndex(i);
            }
        }
        QApplication::processEvents();
        return widget.sizeHint().height();
    };
    widget.show();
    const int rgb_height = height_of("RGB");
    assert(height_of("CMYK") > rgb_height);
    assert(height_of("B/W") == rgb_height && height_of("LAB") == rgb_height);
}

// F43e: a dica diz a cor que o clique daria, e a lupa acompanha o arraste sem mudar a cor escolhida.
void TestHintAndLoupe() {
    std::cout << "[12] dica de cor e lupa, nos quatro formatos e nas duas larguras..." << std::endl;
    for (const QSize& size : kPanelSizes) {
        for (const ColorWheelShape shape : kAllShapes) {
            QWidget window;
            window.resize(600, 500);
            ColorWheelWidget wheel(&window);
            wheel.setGeometry(100, 120, size.width(), size.height());
            window.show();
            wheel.SetShape(shape);
            wheel.SetColor(kTargets[0]);
            const Color32 before = wheel.PrimaryColor();
            const Geo::Layout layout = wheel.ShapeLayout();
            assert(wheel.ColorHintAt(QPointF(1, size.height() - 1)).isEmpty());   // canto: fora do formato

            const Geo::Hsv wanted = ToHsv(kTargets[1]);
            const QPointF main = Geo::MainIndicator(layout, shape, wanted);
            const QPointF side = Geo::SecondaryIndicator(layout, shape, wanted);
            for (const QPointF& at : {main, side}) {
                const QString hint = wheel.ColorHintAt(at);
                assert(hint.contains("H ") && wheel.PrimaryColor() == wheel.CurrentColor());
                int changes = 0;
                const auto link = QObject::connect(&wheel, &ColorWheelWidget::colorChanged, [&](Color32) { ++changes; });
                QHelpEvent help(QEvent::ToolTip, at.toPoint(), wheel.mapToGlobal(at.toPoint()));
                QApplication::sendEvent(&wheel, &help);
                assert(changes == 0 && QToolTip::text() == wheel.ColorHintAt(at.toPoint()));   // só olhar não escolhe
                assert(window.findChild<ColorLoupe*>() == nullptr || !window.findChild<ColorLoupe*>()->isVisible());

                const Color32 start = wheel.CurrentColor();
                SendMouse(wheel, QEvent::MouseButtonPress, at);
                assert(changes == 1);
                assert(hint.startsWith(ColorHexText(wheel.CurrentColor())));   // a dica acertou
                auto* loupe = window.findChild<ColorLoupe*>();
                assert(loupe && loupe->isVisible() && loupe->parentWidget() == &window);
                assert(loupe->Before() == start && loupe->Now() == wheel.CurrentColor());
                assert(window.rect().contains(loupe->geometry()));
                assert(!loupe->geometry().contains(wheel.mapTo(&window, at.toPoint())));   // não cobre a ponta
                SendMouse(wheel, QEvent::MouseMove, at + QPointF(3, 2));
                assert(loupe->Before() == start && loupe->Now() == wheel.CurrentColor());
                SendMouse(wheel, QEvent::MouseButtonRelease, at + QPointF(3, 2));
                assert(!loupe->isVisible());
                QObject::disconnect(link);
            }

            QAction* toggle = nullptr;
            for (QAction* action : wheel.findChild<QMenu*>()->actions()) {
                toggle = action->text().startsWith("Lupa") ? action : toggle;
            }
            assert(toggle && toggle->isChecked());
            toggle->trigger();
            assert(!wheel.LoupeEnabled() && wheel.Shape() == shape);
            SendMouse(wheel, QEvent::MouseButtonPress, main);
            assert(!window.findChild<ColorLoupe*>()->isVisible());
            SendMouse(wheel, QEvent::MouseButtonRelease, main);
            wheel.SetColor(before);
        }
    }
    QToolTip::hideText();

    // A escolha volta na próxima abertura, sem mexer no formato.
    {
        StartMain window;
        window.SettingsStore().ResetToDefaults();
        QApplication::processEvents();
        ColorWheelWidget& wheel = *FindColorDock(window).wheel;
        assert(wheel.LoupeEnabled());
        wheel.SetShape(ColorWheelShape::Disc);
        wheel.SetLoupeEnabled(false);
        wheel.SetShape(ColorWheelShape::Triangle);
    }
    StartMain window;
    assert(!FindColorDock(window).wheel->LoupeEnabled());
    assert(FindColorDock(window).wheel->Shape() == ColorWheelShape::Triangle);
    window.SettingsStore().ResetToDefaults();
    QApplication::processEvents();
    assert(FindColorDock(window).wheel->LoupeEnabled());
}

// F25: na máscara a roda vira um seletor de tons de cinza: os quatro formatos escolhem pelo valor,
// o indicador acompanha e a imagem do seletor é neutra. Desligar devolve a cor guardada.
void TestGrayscaleWheel() {
    std::cout << "[13] em cinza: cada formato escolhe o tom neutro e volta ao normal..." << std::endl;
    const Color32 red(220, 30, 30, 255);
    for (const QSize& size : kPanelSizes) {
        for (const ColorWheelShape shape : kAllShapes) {
            ColorWheelWidget wheel;
            wheel.resize(size);
            wheel.SetShape(shape);
            wheel.SetColor(red);
            int changes = 0;
            Color32 last;
            QObject::connect(&wheel, &ColorWheelWidget::colorChanged, [&](Color32 c) { last = c; ++changes; });
            wheel.SetGrayscale(true);
            assert(wheel.IsGrayscale());
            assert(wheel.PrimaryColor() == red && changes == 0);   // só a vista muda

            const Geo::Layout layout = wheel.ShapeLayout();
            QPointF pick;
            int expected = 0;
            switch (shape) {
                case ColorWheelShape::RingSquare:
                case ColorWheelShape::Square: {
                    const QRectF& sv = layout.sv_rect;
                    pick = QPointF(sv.center().x(), sv.top() + sv.height() * 0.25);
                    expected = 191;
                    break;
                }
                case ColorWheelShape::Triangle:
                    pick = Geo::TrianglePoint(layout.triangle, 0.5, 0.25);
                    expected = 64;
                    break;
                case ColorWheelShape::Disc:
                    pick = Geo::DiscPoint(layout.disc_center, layout.disc_radius, 45, 0.25);
                    expected = 191;
                    break;
            }
            Click(wheel, pick);
            assert(wheel.CurrentColor() == last);
            assert(last.a == 255 && last.r == last.g && last.g == last.b);
            assert(std::abs(static_cast<int>(last.r) - expected) <= 1);

            if (Geo::HasSideBar(shape)) {
                const QRectF& bar = layout.side_bar;
                Click(wheel, QPointF(bar.center().x(), bar.top() + bar.height() * 0.25));
                assert(wheel.CurrentColor().r == wheel.CurrentColor().g &&
                       wheel.CurrentColor().g == wheel.CurrentColor().b);
                assert(std::abs(static_cast<int>(wheel.CurrentColor().r) - expected) <= 1);
                Click(wheel, QPointF(bar.center().x(), bar.top()));
                assert(wheel.CurrentColor().r >= 254 && wheel.CurrentColor().r == wheel.CurrentColor().b);
            }
            if (Geo::HasHueRing(shape)) {
                const QPointF on_ring(layout.center.x() + (layout.ring_outer + layout.ring_inner) / 2,
                                      layout.center.y());
                Click(wheel, on_ring);
                assert(wheel.CurrentColor().r == wheel.CurrentColor().g &&
                       wheel.CurrentColor().g == wheel.CurrentColor().b);
                assert(std::abs(static_cast<int>(wheel.CurrentColor().r) - 128) <= 1);
            }

            // A imagem dentro da área principal é cinza (amostra longe do indicador).
            wheel.SetColor(red);
            const QImage image = wheel.grab().toImage();
            QPointF sample;
            switch (shape) {
                case ColorWheelShape::RingSquare:
                case ColorWheelShape::Square: {
                    const QRectF& sv = layout.sv_rect;
                    sample = QPointF(sv.left() + sv.width() * 0.2, sv.top() + sv.height() * 0.1);
                    break;
                }
                case ColorWheelShape::Triangle:
                    sample = Geo::TrianglePoint(layout.triangle, 0.5, 0.9);
                    break;
                case ColorWheelShape::Disc:
                    sample = Geo::DiscPoint(layout.disc_center, layout.disc_radius, 180, 0.5);
                    break;
            }
            const QColor pixel = image.pixelColor(sample.toPoint());
            assert(pixel.red() == pixel.green() && pixel.green() == pixel.blue());

            wheel.SetGrayscale(false);
            assert(!wheel.IsGrayscale());
            assert(wheel.CurrentColor() == red);
        }
    }
}

// Na máscara os atalhos de brilho partem do tom que a roda mostra, e sair dela devolve as cores e a
// matiz de quem pinta, avisando o pincel.
void TestGrayscaleKeepsLayerColor() {
    std::cout << "[14] em cinza: atalhos partem do tom a vista e a cor da camada volta..." << std::endl;
    const Color32 blue(30, 60, 200, 255);
    constexpr int kBlueGray = 67;   // a luminosidade dele
    constexpr double kStep = 0.05;
    constexpr int kStepLevels = 13;
    ColorWheelWidget wheel;
    wheel.resize(kPanelSizes[0]);
    wheel.SetPaletteColors(blue, kTargets[0], false);
    int changes = 0;
    Color32 last;
    QObject::connect(&wheel, &ColorWheelWidget::colorChanged, [&](Color32 c) { last = c; ++changes; });

    wheel.SetGrayscale(true);
    wheel.StepColor(30, 0, 0);
    wheel.StepColor(0, kStep, 0);
    assert(changes == 0 && wheel.CurrentColor() == blue);   // matiz e saturação não existem na máscara
    wheel.StepColor(0, 0, -kStep);
    assert(last.r == last.b && std::abs(last.r - (kBlueGray - kStepLevels)) <= 1);
    wheel.StepColor(0, 0, kStep);
    assert(std::abs(last.r - kBlueGray) <= 1);

    Click(wheel, wheel.ShapeLayout().sv_rect.center());
    assert(wheel.CurrentColor() != blue && wheel.LayerPrimaryColor() == blue);
    changes = 0;
    wheel.SetGrayscale(false);
    assert(changes == 1 && last == blue && wheel.CurrentColor() == blue && wheel.SecondaryColor() == kTargets[0]);
    const QRectF square = wheel.ShapeLayout().sv_rect;
    Click(wheel, square.topRight());   // a matiz do quadrado continua a do azul
    assert(wheel.CurrentColor().b > 250 && wheel.CurrentColor().r < 5);

    // Só entrar e sair não muda nem avisa.
    const Color32 before = wheel.CurrentColor();
    changes = 0;
    wheel.SetGrayscale(true);
    wheel.SetGrayscale(false);
    assert(changes == 0 && wheel.CurrentColor() == before);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);

    TestTriangleGeometry();
    TestDiscAndBarGeometry();
    TestShapeSwitchKeepsColor();
    TestSameColorInEveryShape();
    TestDragOutsideClamps();
    TestSlidersBelowWheel();
    TestShapeSurvivesRestart();
    TestHueSliderHoldsOnGray();
    TestBarsShowTheColorTheyGive();
    TestLabTab();
    TestCmykAndGrayTabs();
    TestHintAndLoupe();
    TestGrayscaleWheel();
    TestGrayscaleKeepsLayerColor();

    std::cout << "[PASS] ColorWheelShapes: all 14 checks passed." << std::endl;
    return 0;
}
