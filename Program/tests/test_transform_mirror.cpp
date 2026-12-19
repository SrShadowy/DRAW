// F51c — o quadro do Ctrl+T vira a imagem quando uma alça cruza a borda oposta: a prévia e o
// resultado confirmado saem espelhados (o caminho rápido de `image.scaled` não espelha; ele desenhava
// o conteúdo esticado dentro da caixa sem inverter).
#include "../src/core/base/types.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/tools/transform_overlay.hpp"
#include "../src/tools/transform_tool.hpp"
#include <QApplication>
#include <QColor>
#include <QImage>
#include <QPainter>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

constexpr int32_t kCanvasW = 400;
constexpr int32_t kCanvasH = 300;
// Zona grande o bastante para a alça lateral ficar fora do anel de rotação (raio de 32 px em volta
// do canto): com quadro pequeno, o meio da borda cai no anel e o arraste gira em vez de escalar.
constexpr RectI kZone(150, 170, 250, 290);   // 100 x 120 de conteúdo na camada
constexpr Color32 kRed(255, 0, 0, 255);
constexpr Color32 kBlue(0, 0, 255, 255);
// O marcador azul fica perto da borda esquerda/superior da zona: é ele que mostra a inversão. É um
// bloco (e não 1 px) para a interpolação da escala não apagar a cor.
constexpr int kMarkerInset = 2;
constexpr int kMarkerSize = 4;
// Quanto a alça passa da borda oposta: uma largura/altura inteira, então o resultado espelhado
// tem exatamente o tamanho da captura (1 px de origem por 1 px de destino).
constexpr int kMirrorWidth = kZone.x1 - kZone.x0;
constexpr int kMirrorHeight = kZone.y1 - kZone.y0;
// Folga para o arredondamento da matriz: o marcador só é procurado no terço final da faixa.
constexpr int kFarThirdNumerator = 2;
constexpr int kThirdDenominator = 3;
constexpr int kBlueLead = 160;

struct Rig {
    Canvas canvas{kCanvasW, kCanvasH, 300.0};
    TransformTool tool;

    Rig() {
        Layer* layer = canvas.GetLayer(0);
        for (int32_t y = kZone.y0; y < kZone.y1; ++y) {
            for (int32_t x = kZone.x0; x < kZone.x1; ++x) {
                layer->Grid().SetPixel(x, y, kRed);
            }
        }
        for (int dy = 0; dy < kMarkerSize; ++dy) {
            for (int dx = 0; dx < kMarkerSize; ++dx) {
                layer->Grid().SetPixel(kZone.x0 + kMarkerInset + dx, kZone.y0 + kMarkerInset + dy, kBlue);
            }
        }
        layer->BumpRevision();
        canvas.GetSelection().SelectRect(kZone);
        tool.SetViewZoom(1.0);
        tool.Begin(canvas);
        assert(tool.IsActive());
    }

    [[nodiscard]] QPointF RightEdge() const {
        const QRectF box = tool.GetBoundingBox();
        return QPointF(box.right(), box.center().y());
    }

    [[nodiscard]] QPointF BottomRight() const {
        const QRectF box = tool.GetBoundingBox();
        return QPointF(box.right(), box.bottom());
    }

    void Drag(QPointF from, QPointF to) {
        assert(tool.MousePress(Vec2(from.x(), from.y())));
        tool.MouseMove(Vec2(to.x(), to.y()), false, false);
        tool.MouseRelease();
    }

    // A prévia do gizmo, pintada num canvas do tamanho do documento (o conteúdo da camada já foi
    // retirado no Begin; o azul que aparece aqui é o da prévia).
    [[nodiscard]] QImage Preview() {
        QImage img(kCanvasW, kCanvasH, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter painter(&img);
        tool.DrawOverlay(painter, canvas);
        painter.end();
        return img;
    }
};

[[nodiscard]] bool BlueAt(const Color32& color) noexcept {
    return color.b - color.r > kBlueLead && color.b - color.g > kBlueLead;
}

// Onde está o marcador azul, dentro de `area` (primeiro em ordem de leitura).
struct Spot {
    int x = -1;
    int y = -1;
    [[nodiscard]] bool Found() const noexcept {
        return x >= 0;
    }
};

[[nodiscard]] Spot FindBlueInPreview(const QImage& img, const RectI& area) {
    for (int y = area.y0; y < area.y1; ++y) {
        for (int x = area.x0; x < area.x1; ++x) {
            const QColor c = img.pixelColor(x, y);
            if (c.blue() - c.red() > kBlueLead && c.blue() - c.green() > kBlueLead) {
                return Spot{x, y};
            }
        }
    }
    return Spot{};
}

[[nodiscard]] Spot FindBlueInLayer(const Layer& layer, const RectI& area) {
    for (int y = area.y0; y < area.y1; ++y) {
        for (int x = area.x0; x < area.x1; ++x) {
            if (BlueAt(layer.Grid().GetPixel(x, y))) {
                return Spot{x, y};
            }
        }
    }
    return Spot{};
}

[[nodiscard]] int FarThird(int start, int size) noexcept {
    return start + size * kFarThirdNumerator / kThirdDenominator;
}

// [1] Escala comum (a alça para fora) continua pelo caminho de sempre: nada é espelhado e o
// marcador da borda esquerda continua perto da borda esquerda.
void TestPlainScaleDoesNotMirror() {
    std::cout << "[1] alca para fora: escala comum, sem espelho..." << std::endl;
    Rig rig;
    const QPointF grab = rig.RightEdge();
    rig.Drag(grab, grab + QPointF(kMirrorWidth, 0));
    const QRectF box = rig.tool.GetBoundingBox();
    assert(std::abs(box.left() - kZone.x0) < 0.001);
    assert(box.width() > kZone.x1 - kZone.x0 + kMirrorWidth / 2);
    rig.tool.Confirm(rig.canvas);

    const Spot spot = FindBlueInLayer(*rig.canvas.GetLayer(0), RectI(kZone.x0, kZone.y0, kZone.x1 + kMirrorWidth, kZone.y1));
    assert(spot.Found() && "a escala comum perdeu o marcador");
    assert(spot.x < kZone.x0 + kMirrorWidth / 2);
}

// [2] A alça direita cruzou a borda esquerda: a prévia mostra o conteúdo virado.
void TestPreviewMirrorsWhenCrossing() {
    std::cout << "[2] alcas cruzadas: a previa ja sai espelhada..." << std::endl;
    Rig rig;
    const QPointF grab = rig.RightEdge();
    rig.Drag(grab, QPointF(kZone.x0 - kMirrorWidth, grab.y()));
    const QRectF box = rig.tool.GetBoundingBox();
    assert(std::abs(box.left() - (kZone.x0 - kMirrorWidth)) < 0.001);
    assert(std::abs(box.width() - kMirrorWidth) < 0.001);

    const RectI band(kZone.x0 - kMirrorWidth, kZone.y0, kZone.x0, kZone.y1);
    const Spot spot = FindBlueInPreview(rig.Preview(), band);
    assert(spot.Found() && "a previa nao tem o marcador");
    // O marcador nasceu na borda ESQUERDA; espelhado, ele aparece do lado direito da faixa.
    assert(spot.x > FarThird(band.x0, kMirrorWidth));
}

// [3] Confirmado, o espelho vale para os pixels da camada (e a origem fica vazia).
void TestConfirmMirrorsLayer() {
    std::cout << "[3] confirmar grava a camada espelhada..." << std::endl;
    Rig rig;
    const QPointF grab = rig.RightEdge();
    rig.Drag(grab, QPointF(kZone.x0 - kMirrorWidth, grab.y()));
    rig.tool.Confirm(rig.canvas);

    Layer* layer = rig.canvas.GetLayer(0);
    const RectI band(kZone.x0 - kMirrorWidth, kZone.y0, kZone.x0, kZone.y1);
    const Spot spot = FindBlueInLayer(*layer, band);
    assert(spot.Found() && "a camada confirmada nao tem o marcador");
    assert(spot.x > FarThird(band.x0, kMirrorWidth));
    // Nada sobrou onde o marcador estava: a captura saiu inteira da origem.
    assert(!BlueAt(layer->Grid().GetPixel(kZone.x0 + kMarkerInset, kZone.y0 + kMarkerInset)));
}

// [4] Canto arrastado através do canto oposto: 180°, com a imagem de cabeça para baixo também.
void TestCornerCrossingMirrorsBothAxes() {
    std::cout << "[4] canto passando pelo oposto: 180 graus..." << std::endl;
    Rig rig;
    const QPointF grab = rig.BottomRight();
    rig.Drag(grab, QPointF(kZone.x0 - kMirrorWidth, kZone.y0 - kMirrorHeight));
    const QRectF box = rig.tool.GetBoundingBox();
    assert(std::abs(box.left() - (kZone.x0 - kMirrorWidth)) < 0.001);
    assert(std::abs(box.top() - (kZone.y0 - kMirrorHeight)) < 0.001);

    const RectI band(kZone.x0 - kMirrorWidth, kZone.y0 - kMirrorHeight, kZone.x0, kZone.y0);
    const Spot preview = FindBlueInPreview(rig.Preview(), band);
    assert(preview.Found() && "a previa do 180 graus nao tem o marcador");
    assert(preview.x > FarThird(band.x0, kMirrorWidth));
    assert(preview.y > FarThird(band.y0, kMirrorHeight));

    rig.tool.Confirm(rig.canvas);
    const Spot spot = FindBlueInLayer(*rig.canvas.GetLayer(0), band);
    assert(spot.Found() && "a camada confirmada nao tem o marcador");
    assert(spot.x > FarThird(band.x0, kMirrorWidth));
    assert(spot.y > FarThird(band.y0, kMirrorHeight));
}

// [5] Confirmar com a alça parada em cima da âncora (quadro degenerado, matriz singular) não perde
// o conteúdo: ele fica na coluna de 1 px, como antes deste caminho existir.
void TestDegenerateFrameKeepsContent() {
    std::cout << "[5] alcas no mesmo ponto: o conteudo vira uma coluna de 1 px..." << std::endl;
    Rig rig;
    const QPointF grab = rig.RightEdge();
    rig.Drag(grab, QPointF(kZone.x0, grab.y()));
    assert(rig.tool.GetBoundingBox().width() <= 1.0);
    rig.tool.Confirm(rig.canvas);

    // O alinhamento do retângulo degenerado pode cair um pixel para um lado ou para o outro.
    const Layer& layer = *rig.canvas.GetLayer(0);
    bool kept = false;
    for (int x = kZone.x0 - 1; x <= kZone.x0 + 1 && !kept; ++x) {
        for (int y = kZone.y0; y < kZone.y1 && !kept; ++y) {
            kept = layer.Grid().GetPixel(x, y).a > 0;
        }
    }
    assert(kept && "o quadro degenerado perdeu o conteudo");
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPlainScaleDoesNotMirror();
    TestPreviewMirrorsWhenCrossing();
    TestConfirmMirrorsLayer();
    TestCornerCrossingMirrorsBothAxes();
    TestDegenerateFrameKeepsContent();
    std::cout << "TransformMirror: todos os testes passaram." << std::endl;
    return 0;
}
