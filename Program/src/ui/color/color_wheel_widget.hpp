#pragma once

#include <QWidget>
#include <QMouseEvent>
#include <QImage>
#include <QLineEdit>
#include <QPointer>
#include "../../core/base/types.hpp"
#include "color_loupe.hpp"
#include "color_wheel_geometry.hpp"

class QAction;
class QMenu;
class QPainter;
class QToolButton;

namespace Draw {

enum class ColorWheelDragTarget : uint8_t {
    None = 0,
    HueRing,
    SvSquare,
    Triangle,
    Disc,
    SideBar     // matiz (formato Quadrado) ou valor (esfera cromática)
};

// Componente Canônico da Roda de Cores moderno estilo Clip Studio Paint / SAI 2
class ColorWheelWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorWheelWidget(QWidget* parent = nullptr);
    ~ColorWheelWidget() override;

    [[nodiscard]] Color32 PrimaryColor() const noexcept { return primary_color_; }
    [[nodiscard]] Color32 SecondaryColor() const noexcept { return secondary_color_; }
    [[nodiscard]] bool IsSecondaryActive() const noexcept { return is_secondary_active_; }
    [[nodiscard]] bool IsTransparentActive() const noexcept { return is_transparent_active_; }

    [[nodiscard]] Color32 CurrentColor() const noexcept {
        if (is_transparent_active_) {
            return Color32::Transparent();
        }
        return is_secondary_active_ ? secondary_color_ : primary_color_;
    }

    void SetColor(Color32 color);
    void SetPaletteColors(Color32 primary, Color32 secondary, bool transparent_active);
    void SwapColors() noexcept;
    void ToggleTransparent() noexcept;

    // F43e: anda a cor ativa em matiz (graus, dá a volta), saturação e brilho (0 a 1, presos na
    // faixa), como se fosse escolhida na roda. Vale em qualquer formato.
    void StepColor(double hue_deg, double saturation, double value);

    // F25: com a máscara como alvo de pintura, a roda mostra e escolhe só tons de cinza (o valor
    // que a máscara guarda). Entrar não mexe na cor nem emite colorChanged; sair devolve as cores
    // de antes, e emite se a ativa mudou.
    [[nodiscard]] bool IsGrayscale() const noexcept { return grayscale_; }
    void SetGrayscale(bool on);
    // As cores de pintar camada, mesmo com a roda em cinza: são elas que voltam na próxima abertura.
    [[nodiscard]] Color32 LayerPrimaryColor() const noexcept { return grayscale_ ? layer_primary_ : primary_color_; }
    [[nodiscard]] Color32 LayerSecondaryColor() const noexcept { return grayscale_ ? layer_secondary_ : secondary_color_; }

    // F43: formato do seletor. Trocar não mexe na cor nem emite colorChanged.
    [[nodiscard]] ColorWheelShape Shape() const noexcept { return shape_; }
    void SetShape(ColorWheelShape shape);
    // Onde as partes do formato atual ficam neste tamanho de widget.
    [[nodiscard]] ColorWheelGeometry::Layout ShapeLayout() const noexcept;

    // F43e: lupa com a cor antiga e a nova ao arrastar. Ligada de fábrica; o botão direito desliga.
    [[nodiscard]] bool LoupeEnabled() const noexcept { return loupe_enabled_; }
    void SetLoupeEnabled(bool enabled);
    // A dica de cor de um ponto: a cor que o clique ali daria ("" fora do formato).
    [[nodiscard]] QString ColorHintAt(const QPointF& pos) const;

signals:
    void colorChanged(Color32 new_color);
    void shownColorChanged();   // por qualquer caminho, também quando é o programa que troca a cor
    void loupeEnabledChanged(bool enabled);
    void shapeChanged(Draw::ColorWheelShape shape);

protected:
    bool event(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    float hue_ = 0.0f; // [0, 360)
    float sat_ = 1.0f; // [0, 1]
    float val_ = 1.0f; // [0, 1]

    Color32 primary_color_{230, 40, 40, 255};
    Color32 secondary_color_{255, 255, 255, 255};
    bool is_secondary_active_ = false;
    bool is_transparent_active_ = false;

    ColorWheelDragTarget drag_target_ = ColorWheelDragTarget::None;
    bool is_internal_update_ = false;

    QLineEdit* hex_input_ = nullptr;

    bool grayscale_ = false;
    Color32 layer_primary_{};     // as cores de antes da máscara (SetGrayscale)
    Color32 layer_secondary_{};
    void RestoreLayerColors();

    QImage sv_image_cache_;
    float cached_hue_ = -1.0f;
    bool sv_cache_grayscale_ = false;

    // F43 (color_wheel_shapes.cpp, color_wheel_paint.cpp): formato, menu e imagem do triângulo
    // (refeita quando a matiz muda) ou da esfera (quando o valor muda).
    ColorWheelShape shape_ = kDefaultColorWheelShape;
    QToolButton* shape_button_ = nullptr;
    QMenu* shape_menu_ = nullptr;
    QImage shape_image_cache_;
    ColorWheelShape shape_cache_shape_ = kDefaultColorWheelShape;
    float shape_cache_key_ = -1;
    bool shape_cache_grayscale_ = false;

    // F43e (color_wheel_shapes.cpp): dica e lupa.
    bool loupe_enabled_ = true;
    QAction* loupe_action_ = nullptr;
    QPointer<ColorLoupe> loupe_;   // filha da janela: pode morrer antes da roda
    Color32 color_before_drag_{};

    void HideLoupe();

    void SetupShapeMenu();
    void SyncShapeMenu();
    void PlaceHeaderWidgets();
    [[nodiscard]] ColorWheelGeometry::Hsv CurrentHsv() const noexcept;
    [[nodiscard]] Color32 ActiveStoredColor() const noexcept {
        return is_secondary_active_ ? secondary_color_ : primary_color_;
    }
    [[nodiscard]] Color32 GrayscaleOf(Color32 color) const noexcept;
    [[nodiscard]] double GrayValue01() const noexcept;
    [[nodiscard]] ColorWheelDragTarget HitTest(const QPointF& pos) const noexcept;
    // A cor que `pos` dá na parte `target` do formato (as outras componentes ficam como estão).
    [[nodiscard]] ColorWheelGeometry::Hsv HsvAt(ColorWheelDragTarget target, const QPointF& pos) const noexcept;
    void UpdateFromMouse(const QPointF& pos);
    void RegenerateShapeCache();
    void PaintIndicator(QPainter& painter, const QPointF& at, double radius);
    void PaintTriangle(QPainter& painter);
    void PaintDisc(QPainter& painter);
    void PaintSideBar(QPainter& painter);

    QRectF GetPrimaryChipBounds() const noexcept;
    QRectF GetSecondaryChipBounds() const noexcept;
    QRectF GetTransparentChipBounds() const noexcept;
    QRectF GetSwapButtonBounds() const noexcept;

    void RegenerateSvCache();
    void PaintColorChips(QPainter& painter);
    void PaintHueRing(QPainter& painter);
    void PaintSvSquare(QPainter& painter);
    void UpdateCurrentColor();
    void SyncHexDisplay();
    void OnHexEdited(const QString& text);
};

} // namespace Draw
