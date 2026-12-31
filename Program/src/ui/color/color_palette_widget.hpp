#pragma once

#include "../../core/base/types.hpp"
#include "../workspace/user_settings_store.hpp"
#include <QWidget>
#include <vector>

class QComboBox;
class QGridLayout;
class QPushButton;
class QScrollArea;

namespace Draw {

// F30 — cores recentes e paleta extraida de uma imagem (apenas preferencias, nunca documento). Mora
// numa aba do painel de cor ou num painel próprio: as amostras ocupam a largura que houver e o
// conteúdo rola quando falta altura.
class ColorPaletteWidget : public QWidget {
    Q_OBJECT

public:
    static constexpr int kDefaultSwatchPx = 20;

    explicit ColorPaletteWidget(UserSettingsStore& store, QWidget* parent = nullptr);

    // Recria as amostras a partir do settings.bin em memoria.
    void Refresh();
    void SetSwatchSize(int side_px) { swatch_px_ = side_px; Refresh(); }

signals:
    void colorPicked(Draw::Color32 color);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] int ColumnsThatFit() const;
    void BuildUi();
    void FillGrid(QGridLayout* grid, const std::vector<Color32>& colors);
    // F40d: paletas nomeadas da biblioteca.
    void RefreshNamedPalettes();
    void FillNamedGrid();
    [[nodiscard]] int SelectedPaletteIndex() const noexcept;
    void NewNamedPalette();
    void RenameNamedPalette();
    void EditNamedPaletteTags();
    void DeleteNamedPalette();
    void ImportNamedPalette();
    void ExportNamedPalette();

    UserSettingsStore& store_;
    QScrollArea* scroll_ = nullptr;
    int swatch_px_ = kDefaultSwatchPx;
    int columns_ = 1;
    bool refresh_queued_ = false;   // no máximo um Refresh por turno durante redimensionamento
    QGridLayout* recent_grid_ = nullptr;
    QGridLayout* palette_grid_ = nullptr;
    QComboBox* named_combo_ = nullptr;
    QPushButton* btn_new_palette_ = nullptr;
    QPushButton* btn_rename_palette_ = nullptr;
    QPushButton* btn_tags_palette_ = nullptr;
    QPushButton* btn_delete_palette_ = nullptr;
    QPushButton* btn_import_palette_ = nullptr;
    QPushButton* btn_export_palette_ = nullptr;
    QGridLayout* named_grid_ = nullptr;
};

} // namespace Draw
