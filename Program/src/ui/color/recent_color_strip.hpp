#pragma once

// As cores usadas por último, numa fila só, para ficar à mão embaixo da roda. Mostra as que cabem na
// largura; a lista inteira continua no painel de cores recentes.

#include "../../core/base/types.hpp"
#include <QWidget>

namespace Draw {

class UserSettingsStore;

class RecentColorStrip : public QWidget {
    Q_OBJECT

public:
    explicit RecentColorStrip(UserSettingsStore& store, QWidget* parent = nullptr);

    [[nodiscard]] int ShownCount() const;
    [[nodiscard]] QRect SwatchRect(int index) const;

signals:
    void colorPicked(Draw::Color32 color);

protected:
    bool event(QEvent* event) override;   // a dica diz a cor
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] int IndexAt(const QPoint& pos) const;   // -1 = fora das amostras

    UserSettingsStore& store_;
};

} // namespace Draw
