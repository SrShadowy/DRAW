#pragma once

#include <QWidget>
#include <QToolButton>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QString>
#include <vector>
#include "tool_palette.hpp"
#include "tool_strip_order.hpp"
#include "../../core/base/types.hpp"

class QVBoxLayout;
class QMenu;
class QShortcut;

namespace Draw {

class ShortcutRegistry;

// Barra vertical com as ferramentas fixas e os atalhos de pincel, numa lista única reordenável
// arrastando (F34e; os atalhos são a F34c).
class ToolStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit ToolStripWidget(QWidget* parent = nullptr);
    ~ToolStripWidget() override = default;

    [[nodiscard]] ToolCategory ActiveCategory() const noexcept {
        return active_category_;
    }

    void SetActiveCategory(ToolCategory cat);
    void SetActiveTool(ToolId id);
    // F12: as dicas das ferramentas fixas passam a mostrar as teclas atuais do registry; chamar
    // de novo quando o usuário remapear atualiza os tooltips sem reconstruir os botões.
    void SetShortcutRegistry(const ShortcutRegistry& registry);
    // F34c/F34e: os atalhos não ditam a altura mínima (o "mais" cobre o que não cabe); o mínimo é
    // o das ferramentas fixas visíveis no modo atual.
    [[nodiscard]] QSize minimumSizeHint() const override;
    // Modo vetorial (camada Linework ativa): mostra só Linework + ferramentas neutras (navegação,
    // conta-gotas). Modo raster: tudo menos Linework.
    void SetVectorMode(bool vector_mode);
    void SetColors(Color32 primary, Color32 secondary, bool transparent = false) noexcept {
        (void)primary; (void)secondary; (void)transparent;
    }

    // F34e: a ordem exibida (fixas e atalhos). A lista é normalizada: fixas que faltarem entram no
    // fim e atalhos repetidos/desconhecidos saem. Não emite orderChanged.
    void SetOrder(const std::vector<ToolStripEntry>& entries);
    [[nodiscard]] const std::vector<ToolStripEntry>& Order() const noexcept { return entries_; }

    // F34c: atalhos de pincel, na ordem exibida. Ids que não existem mais são descartados (entram
    // depois das fixas). Mantido para a compatibilidade do chunk DRAWFAV1 e dos testes.
    void SetFavorites(const std::vector<QString>& preset_ids);
    [[nodiscard]] const std::vector<QString>& Favorites() const noexcept { return favorite_ids_; }
    // Relê nome/ícone e tira os atalhos de pincéis apagados. Avisa por favoritesChanged quando poda.
    void RefreshFavorites();
    // Botão direito ou arrastar para fora. Devolve false se o id não era favorito.
    bool RemoveFavorite(const QString& preset_id);
    // O mesmo do clique no favorito dessa posição. false = não há tantos.
    bool SelectFavoriteAt(size_t position);
    // Põe o atalho na posição da lista (fim quando `insert_at` < 0). false = nada mudou.
    bool PlaceFavorite(const QString& preset_id, int insert_at);
    // As teclas dos favoritos só valem com o dono delas à vista. Nas interfaces por zonas esta barra fica
    // guardada, e o dono passa a ser a janela.
    void SetShortcutHost(QWidget& host);
    // Marca o atalho do pincel escolhido (o mesmo destaque do botão da categoria).
    void SetActivePresetId(const QString& preset_id);

    // Testes: botão do atalho e visibilidade dentro da altura disponível ("mais" cobre o resto).
    [[nodiscard]] QToolButton* FavoriteButton(const QString& preset_id) const noexcept;
    [[nodiscard]] bool IsFavoriteShown(const QString& preset_id) const noexcept;
    [[nodiscard]] QToolButton* MoreButton() const noexcept { return more_button_; }
    // F34f: menu do botão direito de um atalho ("Configurações do Pincel..." e "Remover..."). O
    // eventFilter abre com exec(); os testes chamam direto e disparam as ações.
    [[nodiscard]] QMenu* CreateFavoriteMenu(const QString& preset_id);

signals:
    void categorySelected(ToolCategory cat);
    void toolSelected(ToolId id);
    // F34a: um preset solto sobre um botão da faixa muda de sub-ferramenta.
    void presetDroppedOnCategory(const QString& preset_id, ToolCategory cat);
    // F34c: o atalho foi clicado e a lista mudou (criar, reordenar, remover ou podar).
    void favoriteSelected(const QString& preset_id);
    void favoritesChanged(const std::vector<QString>& preset_ids);
    // F34f: "Configurações do Pincel..." no menu do atalho (a paleta abre o editor).
    void editFavoriteRequested(const QString& preset_id);
    // F34e: a ordem da barra mudou (arrastar para cima/baixo, criar ou remover um atalho).
    void orderChanged(const std::vector<ToolStripEntry>& entries);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct StripButtonInfo {
        ToolStripEntry entry;
        QToolButton* button = nullptr;
    };

    ToolCategory active_category_ = ToolCategory::Pen;
    bool vector_mode_ = false;
    std::vector<ToolStripEntry> entries_;
    std::vector<StripButtonInfo> buttons_;
    const ShortcutRegistry* shortcut_registry_ = nullptr;

    QVBoxLayout* layout_ = nullptr;
    QToolButton* more_button_ = nullptr;
    std::vector<QString> favorite_ids_;
    QString active_favorite_id_;
    // F34f: atalhos de teclado dos favoritos (recriados junto com os botões).
    std::vector<QShortcut*> shortcuts_;
    QWidget* shortcut_host_ = this;

    // Arraste de um item da própria barra: mover na lista; solto fora, o atalho some (F34c).
    QToolButton* drag_button_ = nullptr;
    ToolStripEntry drag_entry_;
    QPoint drag_start_;
    bool suppress_click_ = false;

    void SetupUI();
    void RebuildStrip();
    void RefreshShortcutTooltips();
    // F34f: teclas dos favoritos e a dica deles. Tecla que o programa usa fica com o programa.
    void RebuildFavoriteShortcuts();
    void UpdateButtonStyles();
    // Modo vetorial, folga de altura ("mais") e destaque do atalho ativo.
    void UpdateStripVisibility();
    void UpdateActiveFavoriteStyle();
    void ShowMoreFavorites();
    void OnStripButtonClicked(const ToolStripEntry& entry);
    [[nodiscard]] const StripButtonInfo* ButtonInfoAt(const QPoint& pos) const noexcept;
    // Posição na lista a partir do ponteiro: antes/depois do botão sob o cursor, fim fora deles.
    [[nodiscard]] int InsertionIndexAt(const QPoint& pos) const noexcept;
    [[nodiscard]] int EntryIndex(const ToolStripEntry& entry) const noexcept;
    bool MoveEntry(int from, int to);
    void AfterEntriesChanged();
};

} // namespace Draw
