#pragma once

#include "../../core/base/types.hpp"
#include "../workspace/user_settings_store.hpp"
#include <QWidget>
#include <vector>

class QGridLayout;
class QScrollArea;

namespace Draw {

// F30 — cores recentes e paleta extraida de uma imagem (apenas preferencias, nunca documento). Mora
// numa aba do painel de cor ou num painel próprio: as amostras ocupam a largura que houver e o
// conteúdo rola quando falta altura.
class ColorPaletteWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorPaletteWidget(UserSettingsStore& store, QWidget* parent = nullptr);

    // Recria as amostras a partir do settings.bin em memoria.
    void Refresh();

signals:
    void colorPicked(Draw::Color32 color);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] int ColumnsThatFit() const;
    void BuildUi();
    void FillGrid(QGridLayout* grid, const std::vector<Color32>& colors);

    UserSettingsStore& store_;
    QScrollArea* scroll_ = nullptr;
    int columns_ = 1;
    bool refresh_queued_ = false;   // no máximo um Refresh por turno durante redimensionamento
    QGridLayout* recent_grid_ = nullptr;
    QGridLayout* palette_grid_ = nullptr;
};

} // namespace Draw
