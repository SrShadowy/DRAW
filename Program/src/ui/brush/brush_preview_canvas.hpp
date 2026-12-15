#pragma once

#include "../../brush/brush_engine.hpp"
#include "../../core/canvas/canvas.hpp"
#include <QImage>
#include <QWidget>
#include <memory>
#include <vector>

namespace Draw {

// A camada 0 de `canvas` como imagem RGBA (fora dos tiles = transparente). Lê tile a tile.
[[nodiscard]] QImage LayerImage(const Canvas& canvas);

// F21b — área de teste do editor de pincel. Usa o MESMO BrushEngine num Canvas próprio: o traço sai
// com os mesmos pixels que sairia no documento (mistura, dedo, textura, variação). O fundo é pintado
// na própria camada para a mistura e o dedo terem cor para puxar.
class BrushPreviewCanvas : public QWidget {
    Q_OBJECT

public:
    enum class Background { White, Gray, Stripes, Transparent };

    static constexpr int kCanvasWidth = 640;
    static constexpr int kCanvasHeight = 360;

    explicit BrushPreviewCanvas(QWidget* parent = nullptr);

    void SetParams(const BrushParams& params);
    void SetInkColor(Color32 color);
    void SetBackground(Background background);
    // F21b: entrada simulada dos eventos de MOUSE (a caneta usa pressão/inclinação reais). Pressão em
    // [0, 1] (1 = 100%, o padrão); inclinação em graus [0, 90] (0 = em pé, o padrão).
    void SetSimulatedPressure(double pressure);
    void SetSimulatedTiltDegrees(double degrees);
    [[nodiscard]] double SimulatedPressure() const noexcept { return simulated_pressure_; }
    [[nodiscard]] double SimulatedTiltDegrees() const noexcept { return simulated_tilt_deg_; }
    void Clear();
    // Limpa e redesenha o último traço com os parâmetros atuais (comparar ajustes no mesmo gesto).
    void RepeatLastStroke();
    // Um traço inteiro (pontos do canvas de teste). Vira o "último traço".
    void DrawStroke(const std::vector<StrokePoint>& points);

    [[nodiscard]] const Canvas& GetCanvas() const noexcept { return *canvas_; }
    [[nodiscard]] const std::vector<StrokePoint>& LastStroke() const noexcept { return last_stroke_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;

private:
    void Begin(QPointF pos, double pressure, double tilt, double azimuth, double ms);
    void Move(QPointF pos, double pressure, double tilt, double azimuth, double ms);
    void End();
    void PaintBackground();
    void RefreshImage();
    [[nodiscard]] QRectF ViewRect() const;
    [[nodiscard]] Vec2 ToCanvas(QPointF widget_pos) const;

    std::unique_ptr<Canvas> canvas_;
    BrushEngine engine_;
    Background background_ = Background::White;
    std::vector<StrokePoint> current_stroke_;
    std::vector<StrokePoint> last_stroke_;
    QImage image_;
    bool drawing_ = false;
    double simulated_pressure_ = 1.0;   // F21b: só eventos de mouse
    double simulated_tilt_deg_ = 0.0;   // F21b: só eventos de mouse
};

} // namespace Draw
