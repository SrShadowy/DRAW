// Barra de ações do painel de camadas (botões abaixo da lista). Membros de LayerPanelWidget
// separados de layer_panel_widget.cpp para manter o arquivo dentro do teto de linhas.
#include "layer_panel_widget.hpp"
#include "layer_action_handler.hpp"
#include "../theme/theme.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QPushButton>

namespace Draw {

void LayerPanelWidget::SetupActionToolbar(QVBoxLayout* main_layout) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* btn_l = new QHBoxLayout();
    btn_l->setSpacing(panel_m.strip_margin_h_px);

    auto make_icon_btn = [this](const QIcon& icon, const QString& tip, auto slot_fn, int w = 0) {
        auto* b = new QPushButton(this);
        b->setIcon(icon);
        b->setIconSize(QSize(16, 16));
        b->setFixedHeight(24);
        if (w > 0) {
            b->setFixedWidth(w);
        }
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, slot_fn);
        return b;
    };

    btn_l->addWidget(make_icon_btn(UiIcons::NewFolder(16), UiText::tr("Novo Grupo / Pasta (Ctrl+G)"), &LayerPanelWidget::OnAddFolderClicked));
    btn_l->addWidget(make_icon_btn(UiIcons::NewLayer(16), UiText::tr("Nova Camada"), &LayerPanelWidget::OnNewLayerClicked));
    btn_l->addWidget(make_icon_btn(UiIcons::NewLineworkLayer(16), UiText::tr("Nova Camada Linework (vetorial)"),
                                   &LayerPanelWidget::OnNewLineworkLayerClicked));

    btn_group_ = make_icon_btn(UiIcons::GroupToggle(16), UiText::tr("Agrupar ou Desagrupar"), &LayerPanelWidget::OnGroupToggleClicked);
    btn_l->addWidget(btn_group_);

    btn_move_up_ = make_icon_btn(UiIcons::ArrowUp(14), UiText::tr("Mover para Cima"), &LayerPanelWidget::OnMoveLayerUpClicked, 22);
    btn_l->addWidget(btn_move_up_);

    btn_move_down_ = make_icon_btn(UiIcons::ArrowDown(14), UiText::tr("Mover para Baixo"), &LayerPanelWidget::OnMoveLayerDownClicked, 22);
    btn_l->addWidget(btn_move_down_);

    btn_l->addWidget(make_icon_btn(UiIcons::MergeDown(16), UiText::tr("Mesclar Camada Abaixo"), &LayerPanelWidget::OnMergeDownClicked, 24));
    btn_l->addWidget(make_icon_btn(UiIcons::Trash(16), UiText::tr("Excluir Camada"), &LayerPanelWidget::OnDeleteLayerClicked, 24));
    main_layout->addLayout(btn_l);
}

void LayerPanelWidget::OnNewLineworkLayerClicked() {
    if (coop_hooks_.in_session && coop_hooks_.in_session() && coop_hooks_.add_linework_layer) {
        const int above = (canvas_ && canvas_->ActiveLayer()) ? canvas_->ActiveLayer()->Id() : -1;
        coop_hooks_.add_linework_layer("", above);
        return;
    }
    if (canvas_) {
        LayerActionHandler::NewLayer(*this, *canvas_, history_, LayerType::VectorLinework);
    }
}

} // namespace Draw
