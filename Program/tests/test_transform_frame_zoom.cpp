// Quadro do Ctrl+T com o canvas visto de longe (documento grande cabendo na janela): a linha, as
// alças e a folga do clique têm tamanho fixo na TELA. Antes eram em px de canvas e, a 10% de zoom,
// a linha de 1,5 px virava 0,15 px e a alça de 8 px, menos de 1 px.
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/tools/transform_overlay.hpp"
#include "../src/tools/transform_tool.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int32_t kCanvasWidth = 4000;
constexpr int32_t kCanvasHeight = 3000;
constexpr int kWidgetSize = 520;
constexpr float kFarZoom = 0.1f;
constexpr double kEps = 1e-9;
const RectI kSelected(1000, 800, 3000, 2200);
// O quanto o azul passa do vermelho para o pixel contar como linha do quadro (azul sobre tinta escura).
constexpr int kFrameBlueLead = 80;

// Modelo: as alças e as folgas de clique acompanham o zoom para ficarem iguais na tela.
void TestHandlesKeepScreenSize() {
    std::cout << "[1] alcas e clique com tamanho fixo na tela em qualquer zoom..." << std::endl;
    const QPointF corners[4] = {QPointF(1000, 800), QPointF(3000, 800), QPointF(3000, 2200), QPointF(1000, 2200)};

    for (const double zoom : {1.0, 0.1, 4.0}) {
        const QRectF corner = TransformOverlay::GetHandleRect(TransformHandle::TopLeft, corners, zoom);
        assert(std::abs(corner.width() * zoom - kTransformHandleSizePx) < kEps);
        assert(std::abs(corner.center().x() - 1000) < kEps && std::abs(corner.center().y() - 800) < kEps);
        const QRectF rotate = TransformOverlay::GetHandleRect(TransformHandle::Rotate, corners, zoom);
        assert(std::abs((800 - rotate.center().y()) * zoom - kTransformRotateStemPx) < kEps);
    }
    // Sem zoom informado vale 100% (o tamanho de sempre).
    assert(TransformOverlay::GetHandleRect(TransformHandle::TopLeft, corners).width() == kTransformHandleSizePx);

    // 100 px de canvas para dentro do canto: a 10% são 10 px de tela (pega o canto); a 100% fica
    // longe do canto e move o quadro.
    const Vec2 near_corner(1000 + 100 / std::sqrt(2.0), 800 + 100 / std::sqrt(2.0));
    assert(TransformOverlay::HitTest(near_corner, corners, kFarZoom) == TransformHandle::TopLeft);
    assert(TransformOverlay::HitTest(near_corner, corners, 1) == TransformHandle::Move);
    assert(TransformOverlay::HitTest(near_corner, corners) == TransformHandle::Move);
}

struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(kCanvasWidth, kCanvasHeight, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;

    Rig() {
        // Tinta escura na área selecionada: a linha azul do quadro se destaca dela.
        Layer* layer = canvas->GetLayer(0);
        for (int32_t ty = kSelected.y0 / Tile::SIZE; ty * Tile::SIZE < kSelected.y1; ++ty) {
            for (int32_t tx = kSelected.x0 / Tile::SIZE; tx * Tile::SIZE < kSelected.x1; ++tx) {
                layer->Grid().GetOrCreateTile(tx, ty)->Clear(Color32(40, 30, 30, 255));
            }
        }
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWidgetSize, kWidgetSize);
        widget->show();
        widget->SetZoom(kFarZoom);
        QApplication::processEvents();
        canvas->GetSelection().SelectRect(kSelected);
        widget->StartTransform();
        QApplication::processEvents();
    }

    [[nodiscard]] QPointF Screen(double x, double y) const {
        const Vec2 s = widget->CanvasToScreen(Vec2(x, y), Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void Mouse(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent ev(type, pos, widget->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &ev);
    }
};

// Janela: a 10% de zoom a linha de cima do quadro aparece (tracejado azul de mais de 1 px), e o
// canto se arrasta clicando a poucos px de tela dele.
void TestFrameVisibleFromFar() {
    std::cout << "[2] canvas grande a 10%: o quadro aparece e o canto se arrasta..." << std::endl;
    Rig r;
    assert(r.widget->IsTransformActive());
    assert(std::abs(r.widget->ViewportZoom() - kFarZoom) < 1e-6);

    const QImage shot = r.widget->grab().toImage();
    const QPointF left = r.Screen(kSelected.x0, kSelected.y0);
    const QPointF right = r.Screen(kSelected.x1, kSelected.y0);
    const int row = static_cast<int>(std::lround(left.y()));
    const int x0 = static_cast<int>(std::lround(left.x())) + static_cast<int>(kTransformHandleSizePx);
    const int x1 = static_cast<int>(std::lround(right.x())) - static_cast<int>(kTransformHandleSizePx);
    assert(x1 - x0 > 100);
    int blue = 0;
    for (int x = x0; x < x1; ++x) {
        bool on_frame = false;
        for (int y = row - 1; y <= row + 1; ++y) {
            const QColor c = shot.pixelColor(x, y);
            on_frame = on_frame || (c.blue() - c.red() > kFrameBlueLead);
        }
        blue += on_frame ? 1 : 0;
    }
    // Tracejado: perto de metade da linha é traço. Com a linha em px de canvas não havia nenhum.
    assert(blue * 4 > x1 - x0);

    // Aperta a 5 px de tela do canto de baixo à direita e puxa para fora: o quadro cresce.
    const QRectF before = r.widget->TransformBoundingBox();
    const QPointF corner = r.Screen(kSelected.x1, kSelected.y1);
    const QPointF grab = corner + QPointF(-4, -3);
    r.Mouse(QEvent::MouseButtonPress, grab, Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, grab + QPointF(20, 14), Qt::LeftButton);
    r.Mouse(QEvent::MouseMove, grab + QPointF(40, 28), Qt::LeftButton);
    r.Mouse(QEvent::MouseButtonRelease, grab + QPointF(40, 28), Qt::NoButton);
    const QRectF after = r.widget->TransformBoundingBox();
    assert(after.width() > before.width() + 100 && after.height() > before.height() + 100);
    assert(std::abs(after.left() - before.left()) < 1 && std::abs(after.top() - before.top()) < 1);
    r.widget->CancelTransform();
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestHandlesKeepScreenSize();
    TestFrameVisibleFromFar();
    std::cout << "[PASS] TransformFrameZoom: all 2 checks passed." << std::endl;
    return 0;
}
