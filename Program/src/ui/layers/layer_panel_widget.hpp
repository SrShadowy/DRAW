#pragma once

#include <QWidget>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QPixmap>
#include <QVBoxLayout>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include "../../core/canvas/canvas.hpp"
#include "../../core/history/history_manager.hpp"
#include "layer_mask_actions.hpp"
#include "layer_property_bar.hpp"
#include "layer_row_builder.hpp"
#include "layer_selection_state.hpp"

namespace Draw {

class LayerPanelWidget : public QWidget {
    Q_OBJECT
    friend class LayerRowBuilder;

public:
    explicit LayerPanelWidget(std::shared_ptr<Canvas> canvas, QWidget* parent = nullptr);
    ~LayerPanelWidget() override = default;

    void SetCanvas(std::shared_ptr<Canvas> canvas);
    void RefreshList();
    void SyncActiveControls();
    void UpdateRowsHighlight();
    void HandleLayerClick(size_t layer_idx, Qt::KeyboardModifiers mods);
    [[nodiscard]] std::vector<int> VisibleLayerIdsInOrder() const;
    [[nodiscard]] LayerSelectionState& SelectionState() noexcept { return selection_state_; }
    [[nodiscard]] const LayerSelectionState& SelectionState() const noexcept { return selection_state_; }
    void SetHistoryManager(HistoryManager* h) noexcept { history_ = h; }
    void PromptRenameLayer(Layer* layer);
    void OnRowsReordered(int from_idx, const LayerDrop& drop);
    // Visual das interfaces por zonas: linhas mais altas e sem moldura, cadeado à vista, menos caixas.
    void UseCleanLook();
    void LeaveCleanLook();
    [[nodiscard]] bool IsClean() const noexcept { return clean_; }
    [[nodiscard]] QListWidget* GetListLayers() noexcept { return list_layers_; }

    // Draw Coop (F14/C2, ficha 16 §6b). Vazio fora de sala: o painel funciona como sempre.
    struct CoopLayerHooks {
        std::function<bool()> in_session;   // ha sala sobre o documento exibido
        // "Nova camada" vira pedido ao Host (ele aloca o id e define o dono).
        std::function<void(const std::string& name, int above_layer_id)> add_layer;
        std::function<void(const QString& what)> notify_blocked;
        // false = camada sem dono conhecido. Faixa na cor do dono + apelido na linha.
        std::function<bool(int layer_id, QColor& color, QString& owner_nick)> owner_of;
        // So o anfitriao: participantes que podem receber a camada, e a transferencia.
        std::function<std::vector<std::pair<uint16_t, QString>>()> transfer_targets;
        std::function<void(int layer_id, uint16_t peer_id)> transfer;
        // F25: posso editar a camada? false = já avisou. E a edição de máscara recém-feita, para enviar.
        std::function<bool(int layer_id)> allow_edit;
        std::function<void(const HistoryItem& step)> mask_edited;
        // Mexem em pixels: na sala viram pedido ao Host (C3a).
        std::function<void(int layer_id)> merge_down;
        std::function<void(int layer_id)> duplicate;
        // F52: "Mesclar visíveis" (false) ou "Achatar imagem" (true) viram pedido ao Host.
        std::function<void(bool flatten)> merge_shown;
        // "Nova camada Linework" (C3b): pedido ao Host, que aloca o id e o tipo da camada.
        std::function<void(const std::string& name, int above_layer_id)> add_linework_layer;
    };
    void SetCoopHooks(CoopLayerHooks hooks);
    [[nodiscard]] const CoopLayerHooks& CoopHooks() const noexcept { return coop_hooks_; }
    // F25: ver a máscara no canvas e selecionar por ela.
    void SetMaskHooks(LayerMaskHooks hooks) { mask_hooks_ = std::move(hooks); }
    [[nodiscard]] const LayerMaskHooks& MaskHooks() const noexcept { return mask_hooks_; }
    // true = em sala e `what` ainda nao sincroniza: avisa, desfaz o controle e NAO executa.
    [[nodiscard]] bool CoopBlocks(const QString& what);
    // true = em sala: o pedido foi ao Host (a camada muda quando a resposta chegar). Nao executar.
    [[nodiscard]] bool CoopRequestsMergeDown();
    [[nodiscard]] bool CoopRequestsDuplicate(Layer* clicked);

public slots:
    void OnGroupToggleClicked();
    void OnNewLayerClicked();
    void OnNewLineworkLayerClicked();
    void OnAddFolderClicked();
    void OnMergeDownClicked();
    void OnMergeVisibleClicked();   // F52
    void OnFlattenClicked();        // F52
    void OnDeleteLayerClicked();
    void OnLayerColorToggled(bool checked);
    void OnLayerColorChanged(Color32 main_col, Color32 sub_col);
    void OnBorderToggled(bool checked);
    void OnBorderColorChanged(Color32 color);
    void OnBorderWidthChanged(int width_px);
    void OnBorderHardnessChanged(int percent);
    void UpdateThumbnails();
    // historyChanged do canvas (traço, balde, filtro, desfazer/refazer). Só reconstrói as linhas se
    // algo que elas mostram mudou; reconstruir a cada traço custava 0,6 ms por camada na interface.
    void OnHistoryChanged();

signals:
    void layerChanged();
    void layerAppearanceChanged();
    void layerMetadataChanged();
    // Emitido sempre que a camada ativa é (re)sincronizada: clique, RefreshList (undo, nova camada,
    // reordenar). Não recompõe nada; o receptor decide se o tipo mudou (ex.: paleta Linework).
    void activeLayerTypeChanged(LayerType type);
    // Mesclar ou achatar não fez nada; `reason` diz por quê. Na sala, quem avisa é a recusa do Host.
    void actionRefused(const QString& reason);

private slots:
    void OnLayerSelected(int row);
    void OnOpacityChanged(int value);
    void OnBlendModeChanged(int index);
    void OnClippingToggled(bool checked);
    void OnLockAlphaToggled(bool checked);
    void OnReferenceToggled(bool checked);   // F23c
    void OnMoveLayerUpClicked();
    void OnMoveLayerDownClicked();
    void OnSearchChanged(const QString& query);
    void OnContextMenu(const QPoint& pos);

private:
    std::shared_ptr<Canvas> canvas_;
    HistoryManager* history_ = nullptr;
    LayerSelectionState selection_state_;

    bool clean_ = false;
    QLabel* title_ = nullptr;
    QLineEdit* search_edit_ = nullptr;
    LayerPropertyBar* property_bar_ = nullptr;
    QPushButton* btn_group_ = nullptr;
    QPushButton* btn_move_up_ = nullptr;
    QPushButton* btn_move_down_ = nullptr;
    QListWidget* list_layers_ = nullptr;
    CoopLayerHooks coop_hooks_;
    LayerMaskHooks mask_hooks_;
    std::vector<LayerRowState> row_states_;   // o que as linhas atuais mostram, na ordem da lista
    bool thumbnails_refresh_pending_ = false;

    void SetupUI();
    void MakePropertyBar();
    void SetupHeaderAndList(QVBoxLayout* main_layout);
    void SetupActionToolbar(QVBoxLayout* main_layout);
    void AppendLayerItem(const LayerRowState& state, int& selected_row);
    void ScheduleThumbnailRefresh();
    void SyncActiveLayerControls(Layer* active);
};

} // namespace Draw
