#pragma once

#include <QWidget>
#include <QHBoxLayout>
#include <QPushButton>
#include <QPixmap>
#include <QListWidget>
#include <QListWidgetItem>
#include <QColor>
#include <QString>
#include <string>
#include <vector>
#include "../../core/canvas/canvas.hpp"

namespace Draw {

class LayerPanelWidget;
class LayerRowWidget;

// Tudo o que uma linha do painel mostra ou guarda (menos a miniatura, que tem cache próprio). Estados
// iguais = a linha já construída continua valendo; o que a linha passar a mostrar tem de entrar aqui,
// senão LayerPanelWidget::OnHistoryChanged deixa a linha desatualizada.
struct LayerRowState {
    const Layer* layer = nullptr;   // a linha guarda o ponteiro: camada trocada pede linha nova
    size_t index = 0;
    int folder_depth = 0;           // 0 = fora de pasta
    bool is_active = false;
    bool is_selected = false;
    bool is_visible = false;
    bool is_collapsed = false;
    bool is_clipping = false;
    bool is_locked = false;
    bool has_mask = false;          // F25: a linha mostra o botão da máscara
    bool mask_active = true;        // F25: desativada = X na miniatura
    bool paints_mask = false;       // F25: o pincel pinta na máscara desta camada
    LayerType type = LayerType::Raster;
    BlendMode mode = BlendMode::Normal;
    bool isolates = false;          // pasta isolada: a linha mostra o modo dela
    float opacity{};
    uint32_t color_tag = 0;
    std::string name;
    bool has_owner = false;         // Draw Coop: faixa e apelido do dono
    QColor owner_color;
    QString owner_nick;

    bool operator==(const LayerRowState&) const = default;
};

class LayerRowBuilder {
public:
    static QPixmap GenerateThumbnail(const Canvas* canvas, const Layer* layer);
    // Linhas que o painel mostra, de cima para baixo (camada dentro de pasta recolhida não entra).
    [[nodiscard]] static std::vector<LayerRowState> CaptureRowStates(const LayerPanelWidget& panel,
                                                                     const Canvas& canvas);
    static QWidget* BuildRowWidget(LayerPanelWidget& panel,
                                   Canvas& canvas,
                                   size_t layer_idx,
                                   bool is_active,
                                   bool is_selected,
                                   QListWidgetItem* item);
    static void PromptRenameLayer(LayerPanelWidget& panel, Layer* layer);
    static void UpdateListThumbnails(QListWidget& list_layers, const Canvas& canvas);

private:
    // layer_row_buttons.cpp
    [[nodiscard]] static QPushButton* MakeEyeButton(LayerPanelWidget& panel, Canvas& canvas, Layer* layer,
                                                    QWidget* row_w);
    // Visual limpo: só o olho, sem moldura (a camada ativa já se vê pelo fundo da linha)...
    static void BuildCleanEye(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QWidget* row_w, QHBoxLayout* hl);
    // ...e o cadeado no fim da linha, apagado enquanto está aberto.
    static void BuildLockButton(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QWidget* row_w,
                                QHBoxLayout* hl);
    static void BuildLeftButtonsColumn(
        LayerPanelWidget& panel,
        Canvas& canvas,
        Layer* layer,
        size_t layer_idx,
        bool is_active,
        QWidget* row_w,
        QHBoxLayout* hl,
        LayerRowWidget* typed_row);
    static void BuildCenterPreviewColumn(
        LayerPanelWidget& panel,
        Canvas& canvas,
        Layer* layer,
        QWidget* row_w,
        QHBoxLayout* hl,
        LayerRowWidget* typed_row);
    // F25: a miniatura da máscara, de camada ou de pasta (sem máscara, nada).
    static void BuildMaskChip(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QHBoxLayout* hl,
                              LayerRowWidget* row);
    static void BuildTextInfoColumn(const Layer* layer, QWidget* row_w, QHBoxLayout* hl,
                                    const QString& owner_html = QString());
};

} // namespace Draw
