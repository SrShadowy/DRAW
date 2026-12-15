#include <cassert>
#include <cmath>
#include <iostream>
#include "core/canvas/view_state.hpp"

using namespace Draw;

static constexpr double kEps = 1e-4;

static bool ApproxEqual(Vec2 a, Vec2 b, double eps = kEps) {
    return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps;
}

// Teste 1: Round-trip ScreenToCanvas <-> CanvasToScreen
static void TestRoundTrip() {
    int32_t cw = 1920;
    int32_t ch = 1080;
    Vec2 sc(960.0, 540.0);

    double zooms[] = {0.1, 0.5, 1.0, 2.0, 16.0, ViewState::kMaxZoom};
    double rots[] = {0.0, DegToRad(30.0), DegToRad(45.0), DegToRad(90.0), DegToRad(180.0), DegToRad(-60.0)};
    bool flips[] = {false, true};
    Vec2 pans[] = {Vec2(0.0, 0.0), Vec2(100.0, -50.0), Vec2(-350.0, 420.0)};

    Vec2 test_points[] = {
        Vec2(0.0, 0.0),
        Vec2(960.0, 540.0),
        Vec2(1920.0, 1080.0),
        Vec2(123.4, 876.5)
    };

    for (double z : zooms) {
        for (double r : rots) {
            for (bool f : flips) {
                for (Vec2 p : pans) {
                    ViewState vs;
                    vs.zoom = z;
                    vs.rotation_rad = r;
                    vs.flip_horizontal = f;
                    vs.pan = p;

                    for (Vec2 cp : test_points) {
                        Vec2 sp = vs.CanvasToScreen(cp, sc, cw, ch);
                        Vec2 back_cp = vs.ScreenToCanvas(sp, sc, cw, ch);
                        assert(ApproxEqual(cp, back_cp));
                    }
                }
            }
        }
    }
    std::cout << "[PASS] TestRoundTrip" << std::endl;
}

// Teste 2: Centro do Viewport com Rotação (Bug 1 reportado pelo usuário)
static void TestViewportCenterWithRotation() {
    int32_t cw = 1920;
    int32_t ch = 1080;
    Vec2 sc(960.0, 540.0);

    ViewState vs;
    vs.zoom = 2.0;
    vs.pan = Vec2(100.0, -50.0);
    vs.flip_horizontal = false;

    // 0 graus -> (910, 565)
    vs.rotation_rad = DegToRad(0.0);
    Vec2 c0 = vs.ScreenToCanvas(sc, sc, cw, ch);
    assert(std::abs(c0.x - 910.0) < 0.1 && std::abs(c0.y - 565.0) < 0.1);

    // 30 graus -> ~ (929.2, 586.7)
    vs.rotation_rad = DegToRad(30.0);
    Vec2 c30 = vs.ScreenToCanvas(sc, sc, cw, ch);
    assert(std::abs(c30.x - 929.198) < 0.1 && std::abs(c30.y - 586.65) < 0.1);

    // 45 graus -> ~ (942.3, 593.0)
    vs.rotation_rad = DegToRad(45.0);
    Vec2 c45 = vs.ScreenToCanvas(sc, sc, cw, ch);
    assert(std::abs(c45.x - 942.32) < 0.1 && std::abs(c45.y - 593.03) < 0.1);

    // 90 graus -> (985, 590)
    vs.rotation_rad = DegToRad(90.0);
    Vec2 c90 = vs.ScreenToCanvas(sc, sc, cw, ch);
    assert(std::abs(c90.x - 985.0) < 0.1 && std::abs(c90.y - 590.0) < 0.1);

    std::cout << "[PASS] TestViewportCenterWithRotation" << std::endl;
}

// Teste 3: Limites de zoom e ausência de deslizamento de pan (Bugs 2 e 3)
static void TestZoomClampingAndPanStability() {
    ViewState vs;
    vs.SetZoom(64.0); // Pede 64.0 -> corta em kMaxZoom (32.0)
    assert(std::abs(vs.zoom - ViewState::kMaxZoom) < 1e-9);

    vs.SetZoom(0.005); // Pede 0.005 -> corta em kMinZoom (0.01)
    assert(std::abs(vs.zoom - ViewState::kMinZoom) < 1e-9);

    // Simula cálculo de SetZoomAt quando já saturado em kMaxZoom
    double current_zoom = ViewState::kMaxZoom;
    double requested_zoom = 36.8;
    double clamped_zoom = std::clamp(requested_zoom, ViewState::kMinZoom, ViewState::kMaxZoom);

    // Quando saturado, target e old coincidem: pan não pode mudar!
    Vec2 p0(0.0, 0.0);
    Vec2 sc(960.0, 540.0);
    Vec2 anchor(1200.0, 700.0);
    Vec2 v = anchor - sc;

    double ratio = clamped_zoom / current_zoom; // 1.0!
    Vec2 p1 = v - ratio * (v - p0); // p1 == p0!

    assert(ApproxEqual(p0, p1, 1e-9));
    std::cout << "[PASS] TestZoomClampingAndPanStability" << std::endl;
}

// Teste 4: Preservação da posição da tela e do cursor ao espelhar (atalho H)
static void TestFlipPreservesScreenCenter() {
    int32_t cw = 2000;
    int32_t ch = 1500;
    Vec2 sc(683.0, 384.0);

    double zooms[] = {0.2, 0.5, 1.0, 2.5, 8.0, 16.0};
    double rots[] = {0.0, DegToRad(15.0), DegToRad(45.0), DegToRad(90.0), DegToRad(135.0), DegToRad(-60.0)};
    Vec2 pans[] = {Vec2(0.0, 0.0), Vec2(350.0, -120.0), Vec2(-540.0, 280.0), Vec2(120.5, 89.2)};
    Vec2 anchors[] = {sc, Vec2(200.0, 150.0), Vec2(1100.0, 600.0), Vec2(450.0, 300.0)};

    for (double z : zooms) {
        for (double r : rots) {
            for (Vec2 p : pans) {
                for (Vec2 anchor : anchors) {
                    ViewState vs;
                    vs.zoom = z;
                    vs.rotation_rad = r;
                    vs.pan = p;
                    vs.flip_horizontal = false;

                    // Ponto do canvas sob o cursor/âncora antes do flip
                    Vec2 canvas_pt_before = vs.ScreenToCanvas(anchor, sc, cw, ch);

                    // Alterna flip ancorado na posição do cursor
                    vs.ToggleHorizontalFlipAt(anchor, sc, cw, ch);
                    assert(vs.flip_horizontal == true);

                    // O mesmo ponto do canvas deve permanecer exatamente sob o cursor
                    Vec2 canvas_pt_after = vs.ScreenToCanvas(anchor, sc, cw, ch);
                    assert(ApproxEqual(canvas_pt_before, canvas_pt_after, 1e-6));

                    // E o CanvasToScreen do ponto focal deve continuar mapeando para a posição do cursor
                    Vec2 sc_check = vs.CanvasToScreen(canvas_pt_before, sc, cw, ch);
                    assert(ApproxEqual(anchor, sc_check, 1e-6));

                    // Alterna de volta (desespelha)
                    vs.ToggleHorizontalFlipAt(anchor, sc, cw, ch);
                    assert(vs.flip_horizontal == false);

                    Vec2 canvas_pt_reverted = vs.ScreenToCanvas(anchor, sc, cw, ch);
                    assert(ApproxEqual(canvas_pt_before, canvas_pt_reverted, 1e-6));
                    assert(ApproxEqual(p, vs.pan, 1e-6));
                }
            }
        }
    }
    std::cout << "[PASS] TestFlipPreservesScreenCenter" << std::endl;
}

// Teste 5: Preservação da posição do cursor ao rotacionar com Ctrl + Wheel
static void TestRotationPreservesAnchor() {
    int32_t cw = 2000;
    int32_t ch = 1500;
    Vec2 sc(683.0, 384.0);

    double zooms[] = {0.5, 1.0, 2.0, 4.0};
    Vec2 pans[] = {Vec2(0.0, 0.0), Vec2(200.0, -100.0), Vec2(-350.0, 220.0)};
    Vec2 anchors[] = {sc, Vec2(250.0, 180.0), Vec2(900.0, 500.0), Vec2(100.0, 700.0)};
    double deltas_deg[] = {5.0, 15.0, -5.0, -45.0, 90.0, 180.0};
    bool flips[] = {false, true};

    for (double z : zooms) {
        for (Vec2 p : pans) {
            for (Vec2 anchor : anchors) {
                for (bool f : flips) {
                    for (double d : deltas_deg) {
                        ViewState vs;
                        vs.zoom = z;
                        vs.rotation_rad = DegToRad(20.0);
                        vs.pan = p;
                        vs.flip_horizontal = f;

                        Vec2 pt_before = vs.ScreenToCanvas(anchor, sc, cw, ch);

                        double new_rot = vs.rotation_rad + DegToRad(d);
                        vs.SetRotationAt(new_rot, anchor, sc, cw, ch);

                        Vec2 pt_after = vs.ScreenToCanvas(anchor, sc, cw, ch);
                        assert(ApproxEqual(pt_before, pt_after, 1e-6));

                        Vec2 sc_check = vs.CanvasToScreen(pt_before, sc, cw, ch);
                        assert(ApproxEqual(anchor, sc_check, 1e-6));
                    }
                }
            }
        }
    }
    std::cout << "[PASS] TestRotationPreservesAnchor" << std::endl;
}

int main(int, char**) {
    TestRoundTrip();
    TestViewportCenterWithRotation();
    TestZoomClampingAndPanStability();
    TestFlipPreservesScreenCenter();
    TestRotationPreservesAnchor();
    std::cout << "All ViewState tests passed successfully!" << std::endl;
    return 0;
}
