#include "layer_row_builder.hpp"
#include "layer_drop_target.hpp"
#include "layer_row_menu.hpp"
#include "layer_panel_widget.hpp"
#include "layer_batch_actions.hpp"
#include "layer_list_widgets.hpp"
#include "layer_mask_actions.hpp"
#include "layer_thumbnail_service.hpp"
#include "../theme/project/layer_panel_theme.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QVBoxLayout>
#include <iterator>
#include <QLabel>
#include <QPushButton>
#include <QInputDialog>
#include <QLineEdit>
#include <algorithm>

namespace Draw {

namespace {

// F25: miniatura da máscara na linha da camada (px).
constexpr int kMaskChipSizePx = 26;

QString MaskChipToolTip(const Layer& layer) {
    QString text = layer.PaintsOnMask()
                       ? UiText::tr("Pintando na máscara: preto esconde, branco mostra.\nClique: voltar a pintar na camada")
                       : UiText::tr("Máscara de camada.\nClique: pintar nela");
    text += layer.IsMaskActive() ? UiText::tr("\nShift+clique: desativar") : UiText::tr("\nShift+clique: ativar (está desativada)");
    return text + UiText::tr("\nAlt+clique: ver só a máscara");
}

int ComputeFolderDepth(const Canvas& canvas, const Layer* layer) {
    int depth = 0;
    int cur_parent = layer->ParentFolderId();
    while (cur_parent != 0 && depth < kMaxIndentedFolders) {
        depth++;
        const Layer* pf = canvas.FindLayerById(cur_parent);
        cur_parent = pf ? pf->ParentFolderId() : 0;
    }
    return std::max(1, depth);
}

QString FormatBlendModeName(BlendMode mode) {
    static const char* kModes[] = {
        QT_TRANSLATE_NOOP("Draw::UiText", "Normal"), QT_TRANSLATE_NOOP("Draw::UiText", "Multiplicar"), QT_TRANSLATE_NOOP("Draw::UiText", "Tela"), QT_TRANSLATE_NOOP("Draw::UiText", "Sobreposição"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Luminosidade"), QT_TRANSLATE_NOOP("Draw::UiText", "Sombra"), QT_TRANSLATE_NOOP("Draw::UiText", "Cor"), QT_TRANSLATE_NOOP("Draw::UiText", "Binário"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Escurecer"), QT_TRANSLATE_NOOP("Draw::UiText", "Clarear"), QT_TRANSLATE_NOOP("Draw::UiText", "Subexposição"), QT_TRANSLATE_NOOP("Draw::UiText", "Superexposição"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Luz Direta"), QT_TRANSLATE_NOOP("Draw::UiText", "Luz Suave"), QT_TRANSLATE_NOOP("Draw::UiText", "Diferença"), QT_TRANSLATE_NOOP("Draw::UiText", "Luz Linear"), QT_TRANSLATE_NOOP("Draw::UiText", "Matiz"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Saturação"), QT_TRANSLATE_NOOP("Draw::UiText", "Luminância"), QT_TRANSLATE_NOOP("Draw::UiText", "Cor mais escura"), QT_TRANSLATE_NOOP("Draw::UiText", "Cor mais clara"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Exclusão"), QT_TRANSLATE_NOOP("Draw::UiText", "Luz brilhante"), QT_TRANSLATE_NOOP("Draw::UiText", "Luz do pino"), QT_TRANSLATE_NOOP("Draw::UiText", "Mistura sólida"),
        QT_TRANSLATE_NOOP("Draw::UiText", "Subtrair"), QT_TRANSLATE_NOOP("Draw::UiText", "Dividir"), QT_TRANSLATE_NOOP("Draw::UiText", "Dissolver")
    };
    static_assert(std::size(kModes) == static_cast<size_t>(kLastBlendMode) + 1);
    const int mode_idx = static_cast<int>(mode);
    return (mode_idx >= 0 && mode_idx < static_cast<int>(std::size(kModes))) ? UiText::tr(kModes[mode_idx]) : QString();
}

} // namespace

QPixmap LayerRowBuilder::GenerateThumbnail(const Canvas* canvas, const Layer* layer) {
    QLabel dummy;
    LayerThumbnailService::UpdateThumbnail(&dummy, canvas, layer);
    return dummy.pixmap();
}

std::vector<LayerRowState> LayerRowBuilder::CaptureRowStates(const LayerPanelWidget& panel,
                                                             const Canvas& canvas) {
    std::vector<LayerRowState> states;
    const size_t count = canvas.LayerCount();
    const size_t active_idx = canvas.ActiveLayerIndex();
    const auto& coop = panel.CoopHooks();
    const bool shows_owner = coop.in_session && coop.in_session() && coop.owner_of;
    states.reserve(count);

    for (size_t i = count; i > 0; --i) {
        const size_t idx = i - 1;
        const Layer* layer = canvas.GetLayer(idx);
        if (!layer) {
            continue;
        }
        const bool in_folder = (layer->ParentFolderId() != 0);
        if (in_folder) {
            const Layer* parent_folder = canvas.FindLayerById(layer->ParentFolderId());
            if (parent_folder && parent_folder->IsCollapsed()) {
                continue;
            }
        }

        LayerRowState state;
        state.layer = layer;
        state.index = idx;
        state.folder_depth = in_folder ? ComputeFolderDepth(canvas, layer) : 0;
        state.is_active = (idx == active_idx);
        state.is_selected = panel.SelectionState().IsSelected(layer->Id());
        state.is_visible = layer->IsVisible();
        state.is_collapsed = layer->IsCollapsed();
        state.is_clipping = layer->IsClippingGroup();
        state.has_mask = layer->HasMask();
        state.mask_active = layer->IsMaskActive();
        state.paints_mask = layer->PaintsOnMask();
        state.type = layer->Type();
        state.mode = layer->Mode();
        state.isolates = layer->IsolatesContent();
        state.opacity = layer->Opacity();
        state.color_tag = layer->ColorTag();
        state.name = layer->Name();
        if (shows_owner) {
            state.has_owner = coop.owner_of(layer->Id(), state.owner_color, state.owner_nick);
        }
        if (!state.has_owner) {
            state.owner_color = QColor();
            state.owner_nick.clear();
        }
        states.push_back(std::move(state));
    }
    return states;
}

void LayerRowBuilder::BuildLeftButtonsColumn(
    LayerPanelWidget& panel,
    Canvas& canvas,
    Layer* layer,
    size_t layer_idx,
    bool is_active,
    QWidget* row_w,
    QHBoxLayout* hl,
    LayerRowWidget* typed_row) {
    const auto& list_m = Theme::Active().metrics.list;
    auto* left_box = new QVBoxLayout();
    left_box->setContentsMargins(0, 0, 0, 0);
    left_box->setSpacing(1);
    left_box->setAlignment(Qt::AlignCenter);

    auto* btn_vis = new QPushButton(row_w);
    btn_vis->setFixedSize(list_m.layer_btn_w_px, list_m.layer_btn_h_px);
    btn_vis->setIcon(UiIcons::Eye(layer->IsVisible(), 14));
    btn_vis->setIconSize(QSize(14, 14));
    btn_vis->setToolTip(UiText::tr("Visibilidade"));
    btn_vis->setStyleSheet(ThemeProject::LayerPanelTheme::MiniIconButtonStyle(true));
    btn_vis->setContextMenuPolicy(Qt::CustomContextMenu);

    QObject::connect(btn_vis, &QPushButton::clicked, &panel, [&panel, &canvas, layer]() {
        LayerBatchActions::ApplyVisibility(panel, canvas, panel.history_, layer, !layer->IsVisible());
    });
    QObject::connect(btn_vis, &QPushButton::customContextMenuRequested, &panel,
                     [&panel, &canvas, layer, btn_vis](const QPoint& pt) {
        LayerRowMenu::ShowColorTagMenu(panel, canvas, layer, btn_vis->mapToGlobal(pt));
    });
    left_box->addWidget(btn_vis);

    auto* btn_pen = new QPushButton(row_w);
    btn_pen->setFixedSize(list_m.layer_btn_w_px, list_m.layer_btn_h_px);
    if (is_active) {
        btn_pen->setIcon(UiIcons::PenNib(14));
        btn_pen->setIconSize(QSize(14, 14));
        btn_pen->setToolTip(UiText::tr("Camada Ativa para Edição"));
    } else {
        btn_pen->setToolTip(UiText::tr("Clique para Ativar Camada"));
    }
    btn_pen->setStyleSheet(ThemeProject::LayerPanelTheme::MiniIconButtonStyle(false));
    typed_row->pen_btn = btn_pen;
    QObject::connect(btn_pen, &QPushButton::clicked, &panel, [&panel, layer_idx]() {
        panel.HandleLayerClick(layer_idx, Qt::NoModifier);
    });
    left_box->addWidget(btn_pen);
    hl->addLayout(left_box);
}

void LayerRowBuilder::BuildMaskChip(LayerPanelWidget& panel, Canvas& canvas, Layer* layer, QHBoxLayout* hl,
                                    LayerRowWidget* row) {
    if (!layer->HasMask()) {
        return;
    }
    const auto& list_m = Theme::Active().metrics.list;
    // F25: miniatura da máscara, que também é o botão de pintar nela.
    auto* btn_mask = new QPushButton(row);
    btn_mask->setFixedSize(kMaskChipSizePx, list_m.layer_thumb_size_px);
    btn_mask->setIcon(LayerMaskActions::ChipIcon(canvas, *layer, kMaskChipSizePx));
    btn_mask->setIconSize(QSize(kMaskChipSizePx, kMaskChipSizePx));
    btn_mask->setToolTip(MaskChipToolTip(*layer));
    btn_mask->setStyleSheet(ThemeProject::LayerPanelTheme::ClipButtonStyle());
    btn_mask->setObjectName(QStringLiteral("layerMaskButton"));
    row->mask_btn = btn_mask;
    QObject::connect(btn_mask, &QPushButton::clicked, &panel, [&panel, &canvas, layer]() {
        LayerMaskActions::OnChipClicked(panel, canvas, panel.history_, layer, QApplication::keyboardModifiers());
    });
    hl->addWidget(btn_mask);
}

void LayerRowBuilder::BuildCenterPreviewColumn(
    LayerPanelWidget& panel,
    Canvas& canvas,
    Layer* layer,
    QWidget* row_w,
    QHBoxLayout* hl,
    LayerRowWidget* typed_row) {
    const auto& list_m = Theme::Active().metrics.list;
    if (layer->Type() == LayerType::Folder) {
        auto* btn_fold = new QPushButton(row_w);
        btn_fold->setFixedSize(20, list_m.layer_tag_height_px);
        btn_fold->setIcon(UiIcons::FolderArrow(!layer->IsCollapsed(), 14));
        btn_fold->setIconSize(QSize(14, 14));
        btn_fold->setToolTip(layer->IsCollapsed() ? UiText::tr("Expandir Grupo") : UiText::tr("Recolher Grupo"));
        btn_fold->setStyleSheet(ThemeProject::LayerPanelTheme::FoldButtonStyle());
        QObject::connect(btn_fold, &QPushButton::clicked, &panel, [&panel, layer]() {
            layer->SetCollapsed(!layer->IsCollapsed());
            panel.RefreshList();
        });
        hl->addWidget(btn_fold);
        BuildMaskChip(panel, canvas, layer, hl, typed_row);
        return;
    }

    if (layer->IsClippingGroup()) {
        auto* btn_clip = new QPushButton(row_w);
        btn_clip->setFixedSize(14, list_m.layer_thumb_size_px);
        btn_clip->setIcon(UiIcons::Clipping(true, 14));
        btn_clip->setIconSize(QSize(14, 14));
        btn_clip->setToolTip(UiText::tr("Máscara de Recorte"));
        btn_clip->setStyleSheet(ThemeProject::LayerPanelTheme::ClipButtonStyle());
        QObject::connect(btn_clip, &QPushButton::clicked, &panel, [&panel, layer]() {
            layer->SetClippingGroup(!layer->IsClippingGroup());
            panel.RefreshList();
            emit panel.layerAppearanceChanged();
        });
        hl->addWidget(btn_clip);
    }

    auto* lbl_thumb = new QLabel(row_w);
    lbl_thumb->setFixedSize(list_m.layer_thumb_size_px, list_m.layer_thumb_size_px);
    lbl_thumb->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lbl_thumb->setStyleSheet(ThemeProject::LayerPanelTheme::ThumbnailStyle());
    typed_row->thumb_label = lbl_thumb;
    LayerThumbnailService::UpdateThumbnailAsync(lbl_thumb, &canvas, layer);
    hl->addWidget(lbl_thumb);

    BuildMaskChip(panel, canvas, layer, hl, typed_row);
}

void LayerRowBuilder::BuildTextInfoColumn(const Layer* layer, QWidget* row_w, QHBoxLayout* hl,
                                          const QString& owner_html) {
    const auto& list_m = Theme::Active().metrics.list;
    auto* text_vbox = new QVBoxLayout();
    text_vbox->setSpacing(1);
    text_vbox->setContentsMargins(list_m.layer_row_spacing_px, 0, 0, 0);

    auto* lbl_name = new QLabel(QString::fromStdString(layer->Name()), row_w);
    lbl_name->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lbl_name->setStyleSheet(ThemeProject::LayerPanelTheme::LayerNameStyle());
    text_vbox->addWidget(lbl_name);

    const bool passes_through = layer->Type() == LayerType::Folder && !layer->IsolatesContent();
    const QString subtitle = ThemeProject::LayerPanelTheme::LayerSubtitleHtml(
        passes_through ? UiText::tr("Passar através") : FormatBlendModeName(layer->Mode()),
        static_cast<int>(layer->Opacity() * 100),
        layer->Type() == LayerType::Folder,
        layer->IsClippingGroup()) + owner_html;

    auto* lbl_sub = new QLabel(row_w);
    lbl_sub->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lbl_sub->setText(subtitle);
    lbl_sub->setStyleSheet(ThemeProject::LayerPanelTheme::LayerSubtitleStyle());
    text_vbox->addWidget(lbl_sub);
    hl->addLayout(text_vbox, 1);
}

QWidget* LayerRowBuilder::BuildRowWidget(
    LayerPanelWidget& panel,
    Canvas& canvas,
    size_t layer_idx,
    bool is_active,
    bool is_selected,
    QListWidgetItem* item) {
    Q_UNUSED(item);
    Layer* layer = canvas.GetLayer(layer_idx);
    if (!layer) {
        return nullptr;
    }

    const auto& list_m = Theme::Active().metrics.list;
    auto* row_w = new LayerRowWidget();
    row_w->setObjectName("LayerRow");
    row_w->layer_idx = static_cast<int>(layer_idx);
    row_w->SetSelectionVisual(is_active, is_selected, layer->Type() == LayerType::Folder);
    row_w->has_multi_selection_fn = [&panel]() {
        return panel.SelectionState().Count() > 1;
    };
    row_w->click_fn = [&panel, layer_idx](int, Qt::KeyboardModifiers mods) {
        panel.HandleLayerClick(layer_idx, mods);
    };
    row_w->dbl_fn = [&panel, layer](int) {
        panel.PromptRenameLayer(layer);
    };

    auto* hl = new QHBoxLayout(row_w);
    hl->setContentsMargins(
        list_m.layer_row_margin_h_px,
        list_m.layer_row_margin_v_px,
        list_m.layer_row_spacing_px,
        list_m.layer_row_margin_v_px);
    hl->setSpacing(list_m.layer_row_margin_h_px);

    if (layer->ParentFolderId() != 0) {
        hl->addSpacing(ComputeFolderDepth(canvas, layer) * kFolderIndentPx);
    }

    const uint32_t tag_col = layer->ColorTag();
    const QString col_hex =
        (tag_col != 0) ? QString("#%1").arg(tag_col & 0xFFFFFF, 6, 16, QChar('0')) : "";
    auto* tag_bar = new QLabel(row_w);
    tag_bar->setFixedWidth(list_m.layer_tag_width_px);
    tag_bar->setFixedHeight(list_m.layer_tag_height_px);
    tag_bar->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    tag_bar->setStyleSheet(ThemeProject::LayerPanelTheme::ColorTagStyle(col_hex));
    tag_bar->setToolTip(UiText::tr("Etiqueta de Cor"));
    hl->addWidget(tag_bar);

    // Draw Coop (§6b): faixa na cor do dono + apelido no subtitulo.
    QString owner_html;
    QColor owner_color;
    QString owner_nick;
    const auto& coop = panel.CoopHooks();
    if (coop.in_session && coop.in_session() && coop.owner_of &&
        coop.owner_of(layer->Id(), owner_color, owner_nick)) {
        auto* owner_bar = new QLabel(row_w);
        owner_bar->setFixedWidth(list_m.layer_tag_width_px);
        owner_bar->setFixedHeight(list_m.layer_tag_height_px);
        owner_bar->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        owner_bar->setStyleSheet(ThemeProject::LayerPanelTheme::ColorTagStyle(owner_color.name()));
        owner_bar->setToolTip(UiText::tr("Camada de ") + owner_nick);
        hl->addWidget(owner_bar);
        owner_html = QString(" · <span style='color:%1'><b>%2</b></span>")
                         .arg(owner_color.name(), owner_nick.toHtmlEscaped());
    }

    BuildLeftButtonsColumn(panel, canvas, layer, layer_idx, is_active, row_w, hl, row_w);
    BuildCenterPreviewColumn(panel, canvas, layer, row_w, hl, row_w);
    BuildTextInfoColumn(layer, row_w, hl, owner_html);
    return row_w;
}

void LayerRowBuilder::PromptRenameLayer(LayerPanelWidget& panel, Layer* layer) {
    if (!layer) {
        return;
    }
    bool ok = false;
    const QString cur = QString::fromStdString(layer->Name());
    const QString name = QInputDialog::getText(
        &panel, UiText::tr("Renomear Camada"), UiText::tr("Novo nome da camada:"), QLineEdit::Normal, cur, &ok);
    if (ok && !name.trimmed().isEmpty()) {
        const std::string old_name = layer->Name();
        const std::string new_name = name.trimmed().toStdString();
        if (old_name != new_name) {
            if (panel.history_) {
                panel.history_->RecordRenameLayer(layer->Id(), old_name, new_name);
            }
            layer->SetName(new_name);
            panel.RefreshList();
            emit panel.layerMetadataChanged();
        }
    }
}

void LayerRowBuilder::UpdateListThumbnails(QListWidget& list_layers, const Canvas& canvas) {
    for (int r = 0; r < list_layers.count(); ++r) {
        auto* item = list_layers.item(r);
        if (!item) {
            continue;
        }
        const size_t idx = static_cast<size_t>(item->data(Qt::UserRole).toInt());
        auto* row_w = dynamic_cast<LayerRowWidget*>(list_layers.itemWidget(item));
        const Layer* layer = canvas.GetLayer(idx);
        if (!row_w || !layer) {
            continue;
        }
        if (row_w->thumb_label) {
            LayerThumbnailService::UpdateThumbnailAsync(row_w->thumb_label, &canvas, layer);
        }
        if (row_w->mask_btn && layer->HasMask()) {
            row_w->mask_btn->setIcon(LayerMaskActions::ChipIcon(canvas, *layer, kMaskChipSizePx));
        }
    }
}

} // namespace Draw
