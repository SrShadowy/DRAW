// F40b — as listas da paleta que juntam pincéis de qualquer sub-ferramenta: favoritos (os atalhos da
// barra da esquerda, F34c) e usados recentemente. Separado para manter os arquivos no teto.
#include "brush_palette_widget.hpp"
#include "brush_preset_drag.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../io/user_settings_favorites_io.hpp"
#include "../common/ui_text.hpp"

#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kListRole = Qt::UserRole + 1;   // qual lista; o texto da tag fica no papel padrão

} // namespace

void BrushPaletteWidget::SetupLists(QVBoxLayout* layout) {
    lbl_empty_list_ = new QLabel(this);
    lbl_empty_list_->setObjectName(QStringLiteral("brushPaletteEmptyList"));
    lbl_empty_list_->setWordWrap(true);
    lbl_empty_list_->hide();
    layout->addWidget(lbl_empty_list_);
}

// Logo depois de "Todas as tags": a posição de cada uma no combo é o valor do enum.
void BrushPaletteWidget::AddListItems() {
    combo_tag_->addItem(UiText::tr("★ Favoritos"));
    combo_tag_->setItemData(static_cast<int>(List::Favorites), static_cast<int>(List::Favorites), kListRole);
    combo_tag_->addItem(UiText::tr("Recentes"));
    combo_tag_->setItemData(static_cast<int>(List::Recent), static_cast<int>(List::Recent), kListRole);
}

BrushPaletteWidget::List BrushPaletteWidget::ShownList() const {
    return combo_tag_ ? static_cast<List>(combo_tag_->currentData(kListRole).toInt()) : List::Topic;
}

std::vector<int> BrushPaletteWidget::ListedPresets() const {
    std::vector<QString> ids;
    if (ShownList() == List::Favorites) {
        ids = favorite_ids_of_ ? favorite_ids_of_() : ids;
    } else {
        for (const std::string& id : recent_presets_.paths) {
            ids.push_back(QString::fromStdString(id));
        }
    }
    return PresetsWithIds(ids);
}

std::vector<int> BrushPaletteWidget::PresetsWithIds(const std::vector<QString>& ids) {
    std::vector<int> listed;
    const auto& presets = BrushManager::Instance().Presets();
    for (const QString& id : ids) {
        const auto found = std::find_if(presets.begin(), presets.end(),
                                        [&id](const BrushPreset& preset) { return BrushPresetKey(preset) == id; });
        if (found != presets.end()) {   // apagado: some da lista
            listed.push_back(static_cast<int>(found - presets.begin()));
        }
    }
    return listed;
}

void BrushPaletteWidget::LeaveList() {
    if (ShownList() == List::Topic) {
        return;
    }
    {
        const QSignalBlocker blocker(combo_tag_);
        combo_tag_->setCurrentIndex(static_cast<int>(List::Topic));
    }
    UpdateHeaderTitle();
    RebuildGridCells();
}

void BrushPaletteWidget::OnFavoritesChanged() {
    if (ShownList() == List::Favorites) {
        RebuildGridCells();
    }
}

void BrushPaletteWidget::NotePresetUsed(const BrushPreset& preset) {
    const QString id = BrushPresetKey(preset);
    UserSettingsRecentIO::Add(recent_presets_, id.toStdString());
    emit presetUsed(id);
}

void BrushPaletteWidget::AddFavoriteAction(QMenu& menu, const BrushPreset& preset) {
    if (!favorite_ids_of_) {
        return;
    }
    const std::vector<QString> favorites = favorite_ids_of_();
    const QString id = BrushPresetKey(preset);
    const bool is_favorite = std::find(favorites.begin(), favorites.end(), id) != favorites.end();
    // Nas interfaces por zonas os favoritos podem estar na coluna das ferramentas ou na barra de cima.
    const QString add = stroke_params_of_ ? UiText::tr("Pôr nos Favoritos")
                                          : UiText::tr("Pôr nos Favoritos (barra da esquerda)");
    QAction* action = menu.addAction(
        is_favorite ? UiText::tr("Tirar dos Favoritos") : add,
        this, [this, id, is_favorite]() { emit favoriteToggled(id, !is_favorite); });
    action->setEnabled(is_favorite || favorites.size() < kMaxFavoritePresets);
}

void BrushPaletteWidget::UpdateEmptyListText() {
    if (!lbl_empty_list_) {
        return;
    }
    const List list = ShownList();
    lbl_empty_list_->setVisible(list != List::Topic && shown_cells_ == 0);
    if (edit_search_ && !edit_search_->text().trimmed().isEmpty()) {
        lbl_empty_list_->setText(UiText::tr("Nenhum pincel desta lista tem esse nome."));
    } else if (list == List::Favorites) {
        lbl_empty_list_->setText(
            UiText::tr("Nenhum favorito ainda: clique com o botão direito num pincel e escolha \"Pôr nos Favoritos\"."));
    } else {
        lbl_empty_list_->setText(UiText::tr("Os pincéis que você usar aparecem aqui."));
    }
}

} // namespace Draw
