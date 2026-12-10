#pragma once

#include <QWidget>
#include <QMouseEvent>
#include <QImage>
#include <QLineEdit>
#include "../../core/types.hpp"

class QPainter;

namespace Draw {

enum class ColorWheelDragTarget : uint8_t {
    None = 0,
    HueRing,
    SvSquare
};

// Componente Canônico da Roda de Cores moderno estilo Clip Studio Paint / SAI 2
class ColorWheelWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorWheelWidget(QWidget* parent = nullptr);
    ~ColorWheelWidget() override = default;

    [[nodiscard]] Color32 PrimaryColor() const noexcept { return primary_color_; }
    [[nodiscard]] Color32 SecondaryColor() const noexcept { return secondary_color_; }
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

signals:
    void colorChanged(Color32 new_color);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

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

    QImage sv_image_cache_;
    float cached_hue_ = -1.0f;

    QRectF GetWheelBounds() const noexcept;
    QRectF GetSvBounds() const noexcept;
    QRectF GetPrimaryChipBounds() const noexcept;
    QRectF GetSecondaryChipBounds() const noexcept;
    QRectF GetTransparentChipBounds() const noexcept;
    QRectF GetSwapButtonBounds() const noexcept;

    void RegenerateSvCache();
    void PaintColorChips(QPainter& painter);
    void PaintHueRing(QPainter& painter);
    void PaintSvSquare(QPainter& painter);
    void UpdateSvFromMouse(const QPointF& pos);
    void UpdateHueFromMouse(const QPointF& pos);
    void UpdateCurrentColor();
    void SyncHexDisplay();
    void OnHexEdited(const QString& text);
};

} // namespace Draw
