#include "quick_bar_widget.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QFrame>
#include <QSignalBlocker>
#include <cmath>

namespace Draw {

namespace {

constexpr float kMinShownDegrees = 0.05f;   // abaixo disso a barra mostra 0.0°

// Botão com uma largura de conforto, mas nunca menor que o texto: setMinimumWidth valeria no lugar do
// texto e, com a barra apertada, cortaria a palavra (que muda com a língua e com a fonte).
class BarTextButton : public QPushButton {
public:
    BarTextButton(const QString& label, int comfortable_width, QWidget* parent)
        : QPushButton(label, parent), comfortable_width_(comfortable_width) {}

    [[nodiscard]] QSize sizeHint() const override {
        return QPushButton::sizeHint().expandedTo(QSize(comfortable_width_, 0));
    }
    [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }

private:
    int comfortable_width_;
};

} // namespace

QuickBarWidget::QuickBarWidget(QWidget* parent)
    : QWidget(parent) {
    const auto& panel_m = Theme::Active().metrics.panel;
    setFixedHeight(std::max(34, panel_m.quickbar_height_px));

    auto* layout = new QHBoxLayout(this);
    const int margin_h = std::clamp(panel_m.quickbar_margin_h_px, 2, 8);
    const int margin_v = std::clamp(panel_m.quickbar_margin_v_px, 1, 4);
    layout->setContentsMargins(margin_h, margin_v, margin_h, margin_v);
    layout->setSpacing(std::clamp(panel_m.quickbar_spacing_px, 3, 6));

    auto add_sep = [this, layout]() {
        auto* line = new QFrame(this);
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        line->setFixedHeight(18);
        layout->addWidget(line);
    };

    auto make_text_btn = [this](const QString& label, const QString& tip, int min_w) {
        auto* btn = new BarTextButton(label, min_w, this);
        btn->setFixedHeight(24);
        btn->setStyleSheet(QStringLiteral("QPushButton { padding: 2px 6px; }"));
        if (!tip.isEmpty()) {
            btn->setToolTip(tip);
        }
        return btn;
    };

    auto make_step_btn = [this](const QString& label, const QString& tip = QString()) {
        auto* btn = new QPushButton(label, this);
        btn->setFixedSize(24, 24);
        btn->setStyleSheet("QPushButton { padding: 0px; font-weight: bold; }");
        if (!tip.isEmpty()) {
            btn->setToolTip(tip);
        }
        return btn;
    };

    // 0. Ações Rápidas de Arquivo
    auto* btn_new = make_text_btn(UiText::tr("Novo"), UiText::tr("Novo Canvas (Ctrl+N)"), 42);
    connect(btn_new, &QPushButton::clicked, this, &QuickBarWidget::newRequested);

    auto* btn_open = make_text_btn(UiText::tr("Abrir"), UiText::tr("Abrir Canvas (Ctrl+O)"), 42);
    connect(btn_open, &QPushButton::clicked, this, &QuickBarWidget::openRequested);

    auto* btn_save = make_text_btn(UiText::tr("Salvar"), UiText::tr("Salvar Canvas (Ctrl+S)"), 46);
    connect(btn_save, &QPushButton::clicked, this, &QuickBarWidget::saveRequested);

    layout->addWidget(btn_new);
    layout->addWidget(btn_open);
    layout->addWidget(btn_save);
    add_sep();

    // 1. Desfazer / Refazer
    auto* btn_undo = make_text_btn(UiText::tr("Desfazer"), UiText::tr("Desfazer (Ctrl+Z)"), 42);
    connect(btn_undo, &QPushButton::clicked, this, &QuickBarWidget::undoRequested);

    auto* btn_redo = make_text_btn(UiText::tr("Refazer"), UiText::tr("Refazer (Ctrl+Y)"), 42);
    connect(btn_redo, &QPushButton::clicked, this, &QuickBarWidget::redoRequested);

    layout->addWidget(btn_undo);
    layout->addWidget(btn_redo);
    add_sep();

    // 2. Zoom Controls
    auto* btn_zoom_out = make_step_btn("-", UiText::tr("Reduzir Zoom"));
    connect(btn_zoom_out, &QPushButton::clicked, this, &QuickBarWidget::zoomOutRequested);

    zoom_label_ = new QLabel("100%", this);
    zoom_label_->setMinimumWidth(40);
    zoom_label_->setAlignment(Qt::AlignCenter);

    auto* btn_zoom_in = make_step_btn("+", UiText::tr("Aumentar Zoom"));
    connect(btn_zoom_in, &QPushButton::clicked, this, &QuickBarWidget::zoomInRequested);

    auto* btn_zoom_100 = make_text_btn("100%", UiText::tr("Resetar Zoom para 100%"), 40);
    connect(btn_zoom_100, &QPushButton::clicked, this, &QuickBarWidget::zoomResetRequested);

    layout->addWidget(btn_zoom_out);
    layout->addWidget(zoom_label_);
    layout->addWidget(btn_zoom_in);
    layout->addWidget(btn_zoom_100);
    add_sep();

    // 3. Rotation Controls
    auto* btn_rot_ccw = make_step_btn("<", UiText::tr("Rotacionar Anti-Horário"));
    connect(btn_rot_ccw, &QPushButton::clicked, this, &QuickBarWidget::rotateCcwRequested);

    rot_label_ = new QLabel("0.0°", this);
    rot_label_->setMinimumWidth(42);
    rot_label_->setAlignment(Qt::AlignCenter);

    auto* btn_rot_cw = make_step_btn(">", UiText::tr("Rotacionar Horário"));
    connect(btn_rot_cw, &QPushButton::clicked, this, &QuickBarWidget::rotateCwRequested);

    btn_rot_reset_ = make_text_btn("0°", UiText::tr("Resetar Rotação para 0°"), 30);
    btn_rot_reset_->setObjectName("btnRotateReset");
    btn_rot_reset_->setCheckable(true);
    connect(btn_rot_reset_, &QPushButton::clicked, this, [this]() {
        btn_rot_reset_->setChecked(rotated_);   // quem acende é a vista, não o clique
        emit rotateResetRequested();
    });

    layout->addWidget(btn_rot_ccw);
    layout->addWidget(rot_label_);
    layout->addWidget(btn_rot_cw);
    layout->addWidget(btn_rot_reset_);
    add_sep();

    // 4. Flip View & Detach Canvas (F11)
    btn_flip_ = make_text_btn(UiText::tr("Espelho"), UiText::tr("Espelho da visualização horizontal"), 82);
    btn_flip_->setIcon(UiIcons::Swap());
    btn_flip_->setObjectName("btnViewFlip");
    btn_flip_->setCheckable(true);
    connect(btn_flip_, &QPushButton::clicked, this, [this]() {
        btn_flip_->setChecked(flipped_);
        emit flipToggled();
    });
    layout->addWidget(btn_flip_);

    btn_float_ = make_text_btn(UiText::tr("Destacar"), UiText::tr("Destacar ou reencaixar o canvas (Ctrl+Shift+F)"), 92);
    btn_float_->setIcon(UiIcons::Detach());
    btn_float_->setCheckable(true);
    connect(btn_float_, &QPushButton::clicked, this, &QuickBarWidget::floatToggled);
    layout->addWidget(btn_float_);
    add_sep();

    // 5. Suavização / Estabilizador
    auto* stab_lbl = new QLabel(UiText::tr("Suavização:"), this);
    LiveTheme::Style(*stab_lbl, []() { return ThemeProject::WorkspaceWidgetsTheme::QuickBarStabilizerLabelStyle(); });
    stabilizer_combo_ = new QComboBox(this);
    stabilizer_combo_->setFixedHeight(24);
    stabilizer_combo_->setMinimumWidth(58);
    for (int i = 0; i <= 15; ++i) {
        stabilizer_combo_->addItem(QString::number(i), i);
    }
    for (int s = 1; s <= 7; ++s) {
        stabilizer_combo_->addItem(QString("S-%1").arg(s), 15 + s);
    }
    stabilizer_combo_->setCurrentIndex(3); // Default Level 3
    connect(stabilizer_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        emit stabilizerChanged(stabilizer_combo_->itemData(idx).toInt());
    });

    layout->addWidget(stab_lbl);
    layout->addWidget(stabilizer_combo_);
    add_sep();

    // 6. Layout: perfis de workspace (F9b). O combo lista os perfis; os botoes pedem salvar/gerir.
    auto* layout_lbl = new QLabel(UiText::tr("Layout:"), this);
    LiveTheme::Style(*layout_lbl, []() { return ThemeProject::WorkspaceWidgetsTheme::QuickBarStabilizerLabelStyle(); });
    profile_combo_ = new QComboBox(this);
    profile_combo_->setFixedHeight(24);
    profile_combo_->setMinimumWidth(90);
    profile_combo_->setToolTip(UiText::tr("Perfil de layout (workspace)"));
    connect(profile_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx >= 0) {
            emit profileSelected(idx);
        }
    });

    auto* btn_save_layout = make_step_btn("+", UiText::tr("Salvar layout atual como novo perfil..."));
    connect(btn_save_layout, &QPushButton::clicked, this, &QuickBarWidget::saveProfileRequested);

    auto* btn_manage_layout = make_step_btn("\u2699", UiText::tr("Gerenciar layouts (Preferências \u2192 Layouts)"));
    connect(btn_manage_layout, &QPushButton::clicked, this, &QuickBarWidget::manageProfilesRequested);

    layout->addWidget(layout_lbl);
    layout->addWidget(profile_combo_);
    layout->addWidget(btn_save_layout);
    layout->addWidget(btn_manage_layout);
    layout->addStretch();
}

void QuickBarWidget::SetZoom(float zoom) {
    if (zoom_label_) {
        zoom_label_->setText(QString("%1%").arg(static_cast<int>(std::round(zoom * 100.0f))));
    }
}

void QuickBarWidget::SetRotation(float deg) {
    rotated_ = std::abs(deg) >= kMinShownDegrees;
    rot_label_->setText(QString("%1°").arg(rotated_ ? deg : 0.0f, 0, 'f', 1));
    btn_rot_reset_->setChecked(rotated_);
}

void QuickBarWidget::SetFlipped(bool flipped) {
    flipped_ = flipped;
    btn_flip_->setChecked(flipped);
}

void QuickBarWidget::SetStabilizerLevel(int level) {
    if (!stabilizer_combo_) {
        return;
    }
    int idx = stabilizer_combo_->findData(level);
    if (idx >= 0 && idx != stabilizer_combo_->currentIndex()) {
        stabilizer_combo_->setCurrentIndex(idx);
    }
}

void QuickBarWidget::SetCanvasFloating(bool floating) {
    if (!btn_float_) {
        return;
    }
    btn_float_->setChecked(floating);
    btn_float_->setText(floating ? UiText::tr("Reencaixar") : UiText::tr("Destacar"));
}

void QuickBarWidget::SetProfileNames(const QStringList& names, int active_index) {
    if (!profile_combo_) {
        return;
    }
    const QSignalBlocker blocker(profile_combo_);
    profile_combo_->clear();
    for (int i = 0; i < names.size(); ++i) {
        profile_combo_->addItem(names[i], i);
    }
    if (active_index >= 0 && active_index < profile_combo_->count()) {
        profile_combo_->setCurrentIndex(active_index);
    }
}

} // namespace Draw
