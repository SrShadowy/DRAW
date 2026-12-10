#pragma once

#include <QWidget>
#include <QPaintEvent>
#include <QMouseEvent>
#include "scratchpad.hpp"

namespace Draw {

// Widget Qt do Scratchpad (Área de mistura e testes de tinta)
class ScratchpadWidget : public QWidget {
    Q_OBJECT

public:
    explicit ScratchpadWidget(QWidget* parent = nullptr);
    ~ScratchpadWidget() override = default;

    void SetActiveColor(Color32 color) noexcept { active_color_ = color; }
    void Clear() noexcept;

signals:
    void colorSampled(Color32 color);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    Scratchpad pad_{200, 150};
    Color32 active_color_{0, 0, 0, 255};
};

} // namespace Draw
