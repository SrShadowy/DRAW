#include "tool_strip_widget.hpp"
#include "../brush/brush_icon_factory.hpp"
#include "../brush/brush_preset_drag.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include <QVBoxLayout>
#include <QKeySequence>
#include <QSet>
#include <QShortcut>
#include <QVariant>
#include <algorithm>

namespace Draw {

namespace {

const StripFixedTool* FixedToolFor(ToolCategory cat) noexcept {
    for (const StripFixedTool& tool : kStripFixedTools) {
        if (tool.category == cat) {
            return &tool;
        }
    }
    return nullptr;
}

const BrushPreset* FindPresetByKey(const QString& key) {
    const auto& presets = BrushManager::Instance().Presets();
    for (const BrushPreset& preset : presets) {
        if (BrushPresetKey(preset) == key) {
            return &preset;
        }
    }
    return nullptr;
}

} // namespace

ToolStripWidget::ToolStripWidget(QWidget* parent)
    : QWidget(parent) {
    setFixedWidth(Theme::Active().metrics.panel.strip_width_px);
    setAcceptDrops(true);   // F34a: alvo do arraste de um preset da paleta
    entries_ = DefaultToolStripEntries();
    SetupUI();
}

void ToolStripWidget::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(
        panel_m.strip_margin_h_px,
        panel_m.strip_margin_v_px,
        panel_m.strip_margin_h_px,
        panel_m.strip_margin_v_px);
    layout_->setSpacing(panel_m.strip_spacing_px);
    // Sem isto, o layout impõe ao widget a altura de TODOS os botões (com os atalhos) e a faixa
    // não encolhe; o mínimo passa a vir de minimumSizeHint(), só com as ferramentas fixas.
    layout_->setSizeConstraint(QLayout::SetNoConstraint);
    RebuildStrip();
}

QSize ToolStripWidget::minimumSizeHint() const {
    const auto& panel_m = Theme::Active().metrics.panel;
    int visible_fixed = 0;
    for (const ToolStripEntry& entry : entries_) {
        if (entry.is_favorite) {
            continue;
        }
        const bool is_linework = (entry.category == ToolCategory::Linework);
        const bool neutral = IsLayerNeutralTool(GetDefaultToolForCategory(entry.category));
        if (neutral || (vector_mode_ == is_linework)) {
            ++visible_fixed;
        }
    }
    const int buttons_height = visible_fixed > 0
        ? visible_fixed * panel_m.strip_button_size_px +
              (visible_fixed - 1) * panel_m.strip_spacing_px
        : 0;
    return QSize(panel_m.strip_width_px, 2 * panel_m.strip_margin_v_px + buttons_height);
}

void ToolStripWidget::SetOrder(const std::vector<ToolStripEntry>& entries) {
    const std::vector<QString> before_favorites = favorite_ids_;
    std::vector<ToolStripEntry> kept;
    for (ToolStripEntry& entry : NormalizeToolStripEntries(entries)) {
        // Atalho de pincel apagado não volta ao disco.
        if (entry.is_favorite && FindPresetByKey(entry.preset_id) == nullptr) {
            continue;
        }
        kept.push_back(std::move(entry));
    }
    const bool pruned = kept != entries;
    if (kept != entries_) {
        entries_ = std::move(kept);
        RebuildStrip();
    }
    if (pruned) {
        emit orderChanged(entries_);
        if (favorite_ids_ != before_favorites) {
            emit favoritesChanged(favorite_ids_);
        }
    }
}

void ToolStripWidget::RebuildStrip() {
    if (!layout_) {
        return;
    }
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    buttons_.clear();
    more_button_ = nullptr;
    favorite_ids_.clear();
    for (QShortcut* shortcut : shortcuts_) {
        delete shortcut;
    }
    shortcuts_.clear();

    const auto& panel_m = Theme::Active().metrics.panel;
    QSet<QString> shortcut_keys;
    for (const ToolStripEntry& entry : entries_) {
        QString tooltip;
        QIcon icon;
        if (entry.is_favorite) {
            const BrushPreset* preset = FindPresetByKey(entry.preset_id);
            if (!preset) {
                continue;   // apagado: RefreshFavorites tira da lista
            }
            tooltip = QStringLiteral("%1\nClique para usar; arraste para reordenar; clique direito abre o menu.")
                          .arg(QString::fromStdString(preset->name));
            icon = BrushIconFactory::GetPresetIcon(*preset);
            favorite_ids_.push_back(entry.preset_id);
            // F34f: o atalho configurado no editor escolhe o pincel de qualquer lugar da janela.
            const QKeySequence sequence = QKeySequence::fromString(
                QString::fromStdString(preset->toolbar_shortcut), QKeySequence::PortableText);
            const QString sequence_key = sequence.toString();
            if (!sequence.isEmpty() && !shortcut_keys.contains(sequence_key)) {
                shortcut_keys.insert(sequence_key);
                auto* shortcut = new QShortcut(sequence, this);
                shortcut->setContext(Qt::WindowShortcut);
                const QString preset_id = entry.preset_id;
                connect(shortcut, &QShortcut::activated, this,
                        [this, preset_id]() { emit favoriteSelected(preset_id); });
                shortcuts_.push_back(shortcut);
            }
        } else {
            const StripFixedTool* fixed = FixedToolFor(entry.category);
            if (!fixed) {
                continue;
            }
            tooltip = FixedToolTooltip(*fixed, shortcut_registry_);
            icon = BrushIconFactory::GetCategoryIcon(entry.category, panel_m.strip_icon_size_px);
        }

        auto* button = new QToolButton(this);
        button->setFixedSize(panel_m.strip_button_size_px, panel_m.strip_button_size_px);
        button->setIconSize(QSize(panel_m.strip_icon_size_px, panel_m.strip_icon_size_px));
        button->setIcon(icon);
        button->setToolTip(tooltip);
        button->setAutoRaise(true);
        button->installEventFilter(this);
        const ToolStripEntry clicked = entry;
        connect(button, &QToolButton::clicked, this,
                [this, clicked]() { OnStripButtonClicked(clicked); });

        layout_->addWidget(button);
        buttons_.push_back({entry, button});
    }

    // F34c: o que não cabe na altura vai para o menu "mais", depois do último botão.
    if (!favorite_ids_.empty()) {
        more_button_ = new QToolButton(this);
        more_button_->setFixedSize(panel_m.strip_button_size_px, panel_m.strip_button_size_px);
        more_button_->setText(QStringLiteral("…"));
        more_button_->setToolTip(QStringLiteral("Mais favoritos"));
        more_button_->setAutoRaise(true);
        connect(more_button_, &QToolButton::clicked, this, &ToolStripWidget::ShowMoreFavorites);
        layout_->addWidget(more_button_);
    }

    layout_->addStretch();
    UpdateStripVisibility();
    UpdateButtonStyles();
    UpdateActiveFavoriteStyle();
}

void ToolStripWidget::OnStripButtonClicked(const ToolStripEntry& entry) {
    if (entry.is_favorite) {
        emit favoriteSelected(entry.preset_id);
        return;
    }
    const StripFixedTool* fixed = FixedToolFor(entry.category);
    if (!fixed) {
        return;
    }
    SetActiveCategory(entry.category);
    // A ferramenta vem antes do filtro: o painel escolhe o último item da categoria e só depois o
    // filtro confirma a categoria (SetCategoryFilter não pode resetar a escolha).
    emit toolSelected(fixed->tool);
    emit categorySelected(entry.category);
}

void ToolStripWidget::SetVectorMode(bool vector_mode) {
    vector_mode_ = vector_mode;
    UpdateStripVisibility();
}

void ToolStripWidget::UpdateButtonStyles() {
    const QString active_style = ThemeProject::ToolPanelTheme::StripButtonStyle(true);
    const QString normal_style = ThemeProject::ToolPanelTheme::StripButtonStyle(false);

    for (auto& item : buttons_) {
        if (!item.button || item.entry.is_favorite) {
            continue;
        }
        item.button->setStyleSheet(
            (item.entry.category == active_category_) ? active_style : normal_style);
    }
}

void ToolStripWidget::SetActiveCategory(ToolCategory cat) {
    if (active_category_ != cat) {
        active_category_ = cat;
        UpdateButtonStyles();
    }
}

void ToolStripWidget::SetActiveTool(ToolId id) {
    ToolCategory cat = GetToolCategory(id);
    SetActiveCategory(cat);
}

void ToolStripWidget::SetShortcutRegistry(const ShortcutRegistry& registry) {
    shortcut_registry_ = &registry;
    RefreshShortcutTooltips();
}

void ToolStripWidget::RefreshShortcutTooltips() {
    for (const StripButtonInfo& info : buttons_) {
        if (info.entry.is_favorite || !info.button) {
            continue;
        }
        if (const StripFixedTool* fixed = FixedToolFor(info.entry.category)) {
            info.button->setToolTip(FixedToolTooltip(*fixed, shortcut_registry_));
        }
    }
}

const ToolStripWidget::StripButtonInfo* ToolStripWidget::ButtonInfoAt(
    const QPoint& pos) const noexcept {
    for (const auto& info : buttons_) {
        if (info.button && info.button->isVisible() && info.button->geometry().contains(pos)) {
            return &info;
        }
    }
    return nullptr;
}

int ToolStripWidget::InsertionIndexAt(const QPoint& pos) const noexcept {
    for (const auto& info : buttons_) {
        if (!info.button || !info.button->isVisible()) {
            continue;
        }
        if (pos.y() < info.button->geometry().center().y()) {
            return EntryIndex(info.entry);
        }
    }
    return static_cast<int>(entries_.size());
}

int ToolStripWidget::EntryIndex(const ToolStripEntry& entry) const noexcept {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i] == entry) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool ToolStripWidget::MoveEntry(int from, int to) {
    if (from < 0 || from >= static_cast<int>(entries_.size()) || to < 0) {
        return false;
    }
    if (from == to || from + 1 == to) {
        return false;   // soltou no mesmo lugar
    }
    ToolStripEntry entry = std::move(entries_[static_cast<std::size_t>(from)]);
    entries_.erase(entries_.begin() + from);
    int target = to > from ? to - 1 : to;
    target = std::clamp(target, 0, static_cast<int>(entries_.size()));
    entries_.insert(entries_.begin() + target, std::move(entry));
    AfterEntriesChanged();
    return true;
}

void ToolStripWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (ToolStripEntryFromMime(event->mimeData()).has_value()) {
        event->acceptProposedAction();   // mover um item da própria barra
        return;
    }
    const QString id = BrushPresetIdFromMime(event->mimeData());
    if (id.isEmpty()) {
        event->ignore();
        return;
    }
    if (const StripButtonInfo* info = ButtonInfoAt(event->position().toPoint())) {
        if (info->entry.is_favorite) {
            event->acceptProposedAction();
        } else if (IsPresetPlatformCategory(info->entry.category)) {
            event->acceptProposedAction();   // F34a: só os botões que hospedam pincéis
        } else {
            event->ignore();
        }
        return;
    }
    // Área livre: cria (ou move para o fim) um atalho favorito.
    if (vector_mode_) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void ToolStripWidget::dropEvent(QDropEvent* event) {
    const QPoint pos = event->position().toPoint();
    if (const auto moved = ToolStripEntryFromMime(event->mimeData())) {
        const int from = EntryIndex(*moved);
        if (from < 0) {
            event->ignore();
            return;
        }
        const bool changed = MoveEntry(from, InsertionIndexAt(pos));
        if (changed) {
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
        return;
    }

    const QString id = BrushPresetIdFromMime(event->mimeData());
    if (id.isEmpty()) {
        event->ignore();
        return;
    }
    if (const StripButtonInfo* info = ButtonInfoAt(pos)) {
        if (!info->entry.is_favorite) {
            if (!IsPresetPlatformCategory(info->entry.category)) {
                event->ignore();
                return;
            }
            // F34a: soltar um pincel da paleta num botão de categoria muda a sub-ferramenta.
            emit presetDroppedOnCategory(id, info->entry.category);
            event->acceptProposedAction();
            return;
        }
    }
    if (vector_mode_) {
        event->ignore();
        return;
    }
    const bool was_favorite = EntryIndex(ToolStripEntry{true, ToolCategory::Brush, id}) >= 0;
    const bool changed = PlaceFavorite(id, InsertionIndexAt(pos));
    // Já era atalho e só voltou para o mesmo lugar: aceitar não muda nada.
    if (changed || was_favorite) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void ToolStripWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    UpdateStripVisibility();
}

void ToolStripWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    UpdateStripVisibility();
}

} // namespace Draw
