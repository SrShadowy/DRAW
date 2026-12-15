#include "tool_panel_page.hpp"
#include "../theme/theme.hpp"
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Draw {

ToolPanelPage::ToolPanelPage(const QString& empty_text, QWidget* parent)
    : QWidget(parent) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    content_ = new QWidget(this);
    content_layout_ = new QVBoxLayout(content_);
    content_layout_->setContentsMargins(0, 0, 0, 0);
    content_layout_->setSpacing(panel_m.panel_spacing_px + 1);
    outer->addWidget(content_);

    empty_label_ = new QLabel(empty_text, this);
    empty_label_->setWordWrap(true);
    empty_label_->setAlignment(Qt::AlignCenter);
    empty_label_->setEnabled(false);   // texto apagado, no tom de "desligado" do tema
    empty_label_->hide();
    outer->addWidget(empty_label_);
}

void ToolPanelPage::SetActive(bool active) {
    active_ = active;
    ApplyActive();
}

void ToolPanelPage::ApplyActive() {
    if (!detached_) {
        setVisible(active_);
        return;
    }
    content_->setVisible(active_);
    empty_label_->setVisible(!active_);
}

QWidget* ToolPanelPage::DetachIntoScrollArea() {
    const auto& panel_m = Theme::Active().metrics.panel;
    detached_ = true;
    if (auto* outer = qobject_cast<QVBoxLayout*>(layout())) {
        outer->setContentsMargins(panel_m.panel_margin_px, panel_m.panel_margin_px,
                                  panel_m.panel_margin_px, panel_m.panel_margin_px);
        outer->addStretch();
    }
    auto* scroll = new ContentSizedScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(this);
    show();
    ApplyActive();
    return scroll;
}

QSize ContentSizedScrollArea::sizeHint() const {
    const QSize base = QScrollArea::sizeHint();
    if (!widget()) {
        return base;
    }
    const int frame = 2 * frameWidth();
    return {base.width(), widget()->sizeHint().height() + frame};
}

} // namespace Draw
