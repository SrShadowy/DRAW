// F34c/F34e — atalhos de pincel na barra da esquerda e a visibilidade do que não cabe: clicar
// escolhe sub-ferramenta + pincel, arrastar reordena (junto com as ferramentas fixas), botão
// direito (ou arrastar para fora) remove, e o excedente vai para o menu "mais".
#include "tool_strip_widget.hpp"
#include "../brush/brush_icon_factory.hpp"
#include "../brush/brush_preset_drag.hpp"
#include "../brush/brush_shortcuts.hpp"
#include "../shortcuts/shortcut_registry.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../io/user_settings_favorites_io.hpp"
#include "../common/ui_text.hpp"
#include "../brush/brush_display_name.hpp"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QMenu>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QShortcut>
#include <QShowEvent>
#include <QLayoutItem>
#include <algorithm>
#include <cstddef>
#include <utility>

namespace Draw {

namespace {

const BrushPreset* FindPresetByKey(const QString& key) {
    const auto& presets = BrushManager::Instance().Presets();
    for (const BrushPreset& preset : presets) {
        if (BrushPresetKey(preset) == key) {
            return &preset;
        }
    }
    return nullptr;
}

// A tecla de "Pincel favorito N", que segue a posição e não o pincel. Vazio = ninguém a escolheu.
QString PositionKeyLine(const ShortcutRegistry* registry, size_t position) {
    const auto action = ShortcutActionOfFavorite(position);
    const auto keys = registry && action ? registry->ActiveSequences(*action) : QList<QKeySequence>();
    if (keys.isEmpty()) {
        return {};
    }
    return QStringLiteral("\n%1: %2").arg(UiText::tr(InfoOf(*action).label),
                                          QKeySequence::listToString(keys, QKeySequence::NativeText));
}

} // namespace

void ToolStripWidget::SetFavorites(const std::vector<QString>& preset_ids) {
    SetOrder(EntriesWithFavorites(preset_ids));
}

void ToolStripWidget::SetShortcutHost(QWidget& host) {
    shortcut_host_ = &host;
    RebuildFavoriteShortcuts();
}

void ToolStripWidget::RebuildFavoriteShortcuts() {
    for (QShortcut* shortcut : shortcuts_) {
        delete shortcut;
    }
    shortcuts_.clear();

    std::vector<QKeySequence> used;
    size_t position = 0;
    for (const StripButtonInfo& info : buttons_) {
        const size_t favorite = info.entry.is_favorite ? position++ : 0;
        const BrushPreset* preset =
            info.entry.is_favorite ? FindPresetByKey(info.entry.preset_id) : nullptr;
        if (!preset || !info.button) {
            continue;
        }
        QString title = BrushDisplayName(*preset);
        const QKeySequence sequence = BrushShortcutOf(*preset);
        if (!sequence.isEmpty()) {
            const QString keys = sequence.toString(QKeySequence::NativeText);
            // Duas ligações na mesma tecla são ambíguas para o Qt, e nenhuma das duas dispara.
            const auto action =
                shortcut_registry_ ? shortcut_registry_->Find(sequence) : std::nullopt;
            const bool repeated = std::find(used.begin(), used.end(), sequence) != used.end();
            if (action) {
                title += UiText::tr("\nAtalho %1 sem efeito: a tecla é de \"%2\".")
                             .arg(keys, UiText::tr(InfoOf(*action).label));
            } else if (repeated) {
                title += UiText::tr("\nAtalho %1 sem efeito: outro pincel usa a tecla.").arg(keys);
            } else {
                title += QStringLiteral(" (%1)").arg(keys);
                used.push_back(sequence);
                auto* shortcut = new QShortcut(sequence, shortcut_host_);
                shortcut->setContext(Qt::WindowShortcut);
                const QString preset_id = info.entry.preset_id;
                connect(shortcut, &QShortcut::activated, this,
                        [this, preset_id]() { emit favoriteSelected(preset_id); });
                shortcuts_.push_back(shortcut);
            }
        }
        title += PositionKeyLine(shortcut_registry_, favorite);
        info.button->setToolTip(
            title + UiText::tr("\nClique para usar; arraste para reordenar; clique direito abre o menu."));
    }
}

void ToolStripWidget::RefreshFavorites() {
    std::vector<ToolStripEntry> kept;
    for (ToolStripEntry& entry : entries_) {
        if (entry.is_favorite && FindPresetByKey(entry.preset_id) == nullptr) {
            continue;
        }
        kept.push_back(std::move(entry));
    }
    const bool pruned = kept.size() != entries_.size();
    entries_ = std::move(kept);
    RebuildStrip();   // nome e ícone podem ter mudado, mesmo sem podar
    if (pruned) {
        emit orderChanged(entries_);
        emit favoritesChanged(favorite_ids_);
    }
}

bool ToolStripWidget::RemoveFavorite(const QString& preset_id) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->is_favorite && it->preset_id == preset_id) {
            entries_.erase(it);
            AfterEntriesChanged();
            return true;
        }
    }
    return false;
}

QMenu* ToolStripWidget::CreateFavoriteMenu(const QString& preset_id) {
    if (FindPresetByKey(preset_id) == nullptr) {
        return nullptr;
    }
    auto* menu = new QMenu(this);
    menu->setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());
    QAction* settings = menu->addAction(UiText::tr("Configurações do Pincel..."));
    connect(settings, &QAction::triggered, this,
            [this, preset_id]() { emit editFavoriteRequested(preset_id); });
    menu->addSeparator();
    QAction* remove = menu->addAction(UiText::tr("Remover pincel da barra de ferramentas"));
    connect(remove, &QAction::triggered, this, [this, preset_id]() { RemoveFavorite(preset_id); });
    return menu;
}

bool ToolStripWidget::PlaceFavorite(const QString& preset_id, int insert_at) {
    if (preset_id.isEmpty() || FindPresetByKey(preset_id) == nullptr) {
        return false;
    }
    int from = -1;
    int favorite_count = 0;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].is_favorite) {
            continue;
        }
        ++favorite_count;
        if (entries_[i].preset_id == preset_id) {
            from = static_cast<int>(i);
        }
    }
    if (from < 0 && favorite_count >= static_cast<int>(kMaxFavoritePresets)) {
        return false;
    }

    int target = insert_at < 0 ? static_cast<int>(entries_.size()) : insert_at;
    if (from >= 0) {
        if (target == from || target == from + 1) {
            return false;   // soltou no mesmo lugar
        }
        ToolStripEntry entry = std::move(entries_[static_cast<std::size_t>(from)]);
        entries_.erase(entries_.begin() + from);
        if (from < target) {
            --target;
        }
        target = std::clamp(target, 0, static_cast<int>(entries_.size()));
        entries_.insert(entries_.begin() + target, std::move(entry));
    } else {
        target = std::clamp(target, 0, static_cast<int>(entries_.size()));
        ToolStripEntry entry;
        entry.is_favorite = true;
        entry.preset_id = preset_id;
        entries_.insert(entries_.begin() + target, std::move(entry));
    }
    AfterEntriesChanged();
    return true;
}

void ToolStripWidget::AfterEntriesChanged() {
    RebuildStrip();
    emit orderChanged(entries_);
    emit favoritesChanged(favorite_ids_);
}

void ToolStripWidget::SetActivePresetId(const QString& preset_id) {
    if (active_favorite_id_ == preset_id) {
        return;
    }
    active_favorite_id_ = preset_id;
    UpdateActiveFavoriteStyle();
}

QToolButton* ToolStripWidget::FavoriteButton(const QString& preset_id) const noexcept {
    for (const auto& info : buttons_) {
        if (info.entry.is_favorite && info.entry.preset_id == preset_id) {
            return info.button;
        }
    }
    return nullptr;
}

bool ToolStripWidget::IsFavoriteShown(const QString& preset_id) const noexcept {
    const QToolButton* button = FavoriteButton(preset_id);
    return button != nullptr && button->isVisible();
}

void ToolStripWidget::UpdateStripVisibility() {
    const auto& panel_m = Theme::Active().metrics.panel;
    const int size = panel_m.strip_button_size_px;
    const int spacing = panel_m.strip_spacing_px;

    int visible_fixed = 0;
    int favorite_count = 0;
    for (auto& info : buttons_) {
        if (!info.button) {
            continue;
        }
        if (info.entry.is_favorite) {
            ++favorite_count;
            continue;
        }
        const bool is_linework = (info.entry.category == ToolCategory::Linework);
        const bool neutral = IsLayerNeutralTool(GetDefaultToolForCategory(info.entry.category));
        const bool visible = neutral || (vector_mode_ == is_linework);
        info.button->setVisible(visible);
        if (visible) {
            ++visible_fixed;
        }
    }

    // Quantos atalhos cabem na altura livre; o "mais" ocupa um dos lugares quando sobra algum.
    int shown = 0;
    bool more_shown = false;
    if (!vector_mode_ && favorite_count > 0) {
        const int used = visible_fixed > 0 ? visible_fixed * size + (visible_fixed - 1) * spacing : 0;
        const int available = height() - 2 * panel_m.strip_margin_v_px;
        const int for_favorites = available - used - (visible_fixed > 0 ? spacing : 0);
        const int fit_slots = for_favorites <= 0 ? 0 : (for_favorites + spacing) / (size + spacing);
        shown = favorite_count > fit_slots ? std::max(0, fit_slots - 1) : favorite_count;
        more_shown = fit_slots > 0 && favorite_count > shown;
    }

    int seen = 0;
    for (auto& info : buttons_) {
        if (!info.button || !info.entry.is_favorite) {
            continue;
        }
        info.button->setVisible(seen < shown);
        ++seen;
    }
    if (more_button_) {
        more_button_->setVisible(more_shown);
    }
}

void ToolStripWidget::UpdateActiveFavoriteStyle() {
    for (auto& info : buttons_) {
        if (!info.button || !info.entry.is_favorite) {
            continue;
        }
        info.button->setStyleSheet(ThemeProject::ToolPanelTheme::StripButtonStyle(
            info.entry.preset_id == active_favorite_id_));
    }
    if (more_button_) {
        more_button_->setStyleSheet(ThemeProject::ToolPanelTheme::StripButtonStyle(false));
    }
}

void ToolStripWidget::ShowMoreFavorites() {
    if (!more_button_) {
        return;
    }
    QMenu menu(this);
    menu.setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());
    bool any = false;
    for (const auto& info : buttons_) {
        if (!info.button || !info.entry.is_favorite || info.button->isVisible()) {
            continue;
        }
        const BrushPreset* preset = FindPresetByKey(info.entry.preset_id);
        if (!preset) {
            continue;
        }
        QAction* action = menu.addAction(BrushIconFactory::GetPresetIcon(*preset),
                                         BrushDisplayName(*preset));
        const QString preset_id = info.entry.preset_id;
        connect(action, &QAction::triggered, this, [this, preset_id]() {
            emit favoriteSelected(preset_id);
        });
        any = true;
    }
    if (!any) {
        return;
    }
    menu.exec(more_button_->mapToGlobal(QPoint(more_button_->width(), 0)));
}

bool ToolStripWidget::eventFilter(QObject* watched, QEvent* event) {
    auto* button = qobject_cast<QToolButton*>(watched);
    if (!button) {
        return QWidget::eventFilter(watched, event);
    }
    const StripButtonInfo* info = nullptr;
    for (const auto& candidate : buttons_) {
        if (candidate.button == button) {
            info = &candidate;
            break;
        }
    }
    if (!info) {
        return QWidget::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            drag_button_ = button;
            drag_entry_ = info->entry;
            drag_start_ = mouse->position().toPoint();
            suppress_click_ = false;
        }
        break;
    }
    case QEvent::MouseMove: {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (drag_button_ != button || suppress_click_ ||
            !(mouse->buttons() & Qt::LeftButton)) {
            break;
        }
        if ((mouse->position().toPoint() - drag_start_).manhattanLength() <
            QApplication::startDragDistance()) {
            break;
        }
        QDrag drag(button);
        QMimeData* mime = MakeToolStripEntryMime(drag_entry_);
        if (drag_entry_.is_favorite) {
            // O id do preset continua no arraste: soltar na paleta segue valendo (F34a/F34c).
            mime->setData(QString::fromLatin1(kBrushPresetIdMime), drag_entry_.preset_id.toUtf8());
        }
        drag.setMimeData(mime);
        if (!button->icon().isNull()) {
            drag.setPixmap(button->icon().pixmap(button->iconSize()));
        }
        suppress_click_ = true;
        const Qt::DropAction action = drag.exec(Qt::MoveAction);
        if (action == Qt::IgnoreAction && drag_entry_.is_favorite) {
            RemoveFavorite(drag_entry_.preset_id);   // soltou fora de qualquer alvo
        }
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (drag_button_ == button) {
            const bool swallow = suppress_click_;
            drag_button_ = nullptr;
            suppress_click_ = false;
            if (swallow) {
                button->setDown(false);
                return true;
            }
        }
        break;
    case QEvent::ContextMenu:
        if (info->entry.is_favorite) {
            // F34f: o botão direito abre o menu (configurações ou remover), em vez de remover direto.
            auto* context = static_cast<QContextMenuEvent*>(event);
            if (QMenu* menu = CreateFavoriteMenu(info->entry.preset_id)) {
                menu->setAttribute(Qt::WA_DeleteOnClose);
                menu->popup(context->globalPos());
            }
            return true;
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace Draw
