#pragma once

#include <QColor>
#include <QImage>
#include <QSize>
#include <QWidget>

namespace Draw {

// F42f — prévia da exportação: o desenho sobre a cor do papel, ou sobre o xadrez quando o fundo sai
// transparente.
class ExportPreview : public QWidget {
    Q_OBJECT

public:
    // `thumbnail` = o documento sem o papel; `size` = o tamanho dele, para a proporção.
    ExportPreview(const QImage& thumbnail, QSize size, const QColor& paper, QWidget* parent = nullptr);

    void SetTransparent(bool transparent);

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage thumbnail_;
    QSize size_;
    QColor paper_;
    bool transparent_ = false;
};

} // namespace Draw
