#include "input_preferences_page.hpp"
#include "../shortcuts/shortcut_actions.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Draw {

namespace {

const char* FunctionLabel(ModifierFunction function) {
    switch (function) {
        case ModifierFunction::StraightLine:        return DRAW_UI_TEXT("Draw::UiText", "Reta a partir do último ponto (pincel)");
        case ModifierFunction::TempEyedropper:      return DRAW_UI_TEXT("Draw::UiText", "Conta-gotas enquanto segura");
        case ModifierFunction::Pan:                 return DRAW_UI_TEXT("Draw::UiText", "Mão (mover a tela) enquanto segura");
        case ModifierFunction::DragZoom:            return DRAW_UI_TEXT("Draw::UiText", "Zoom ao arrastar (com a tecla da mão)");
        case ModifierFunction::DragRotate:          return DRAW_UI_TEXT("Draw::UiText", "Girar a vista ao arrastar (com a tecla da mão)");
        case ModifierFunction::TransformKeepAspect: return DRAW_UI_TEXT("Draw::UiText", "Transformar: manter proporção");
        case ModifierFunction::TransformDistort:    return DRAW_UI_TEXT("Draw::UiText", "Transformar: distorcer");
        case ModifierFunction::SelectionAdd:        return DRAW_UI_TEXT("Draw::UiText", "Seleção: somar");
        case ModifierFunction::SelectionSubtract:   return DRAW_UI_TEXT("Draw::UiText", "Seleção: subtrair");
    }
    return "";
}

const char* KeyLabel(ModifierKey key) {
    switch (key) {
        case ModifierKey::None:  return DRAW_UI_TEXT("Draw::UiText", "Nenhuma");
        case ModifierKey::Shift: return DRAW_UI_TEXT("Draw::UiText", "Shift");
        case ModifierKey::Ctrl:  return DRAW_UI_TEXT("Draw::UiText", "Ctrl");
        case ModifierKey::Alt:   return DRAW_UI_TEXT("Draw::UiText", "Alt");
        case ModifierKey::Space: return DRAW_UI_TEXT("Draw::UiText", "Espaço");
    }
    return "";
}

const char* PenActionLabel(PenButtonAction action) {
    switch (action) {
        case PenButtonAction::None:       return DRAW_UI_TEXT("Draw::UiText", "Nenhum");
        case PenButtonAction::Pan:        return DRAW_UI_TEXT("Draw::UiText", "Mão (mover a tela)");
        case PenButtonAction::Eyedropper: return DRAW_UI_TEXT("Draw::UiText", "Conta-gotas");
        case PenButtonAction::EraserHold: return DRAW_UI_TEXT("Draw::UiText", "Borracha enquanto segura");
        case PenButtonAction::DragZoom:   return DRAW_UI_TEXT("Draw::UiText", "Zoom ao arrastar");
        case PenButtonAction::DragRotate: return DRAW_UI_TEXT("Draw::UiText", "Girar a vista ao arrastar");
        case PenButtonAction::Shortcut:   return DRAW_UI_TEXT("Draw::UiText", "Atalho…");
        case PenButtonAction::ContextMenu: return DRAW_UI_TEXT("Draw::UiText", "Menu do canvas (clique direito)");
    }
    return "";
}

const char* PenButtonLabel(PenButton button) {
    return button == PenButton::Lower ? DRAW_UI_TEXT("Draw::UiText", "Botão de baixo (clique direito)")
                                      : DRAW_UI_TEXT("Draw::UiText", "Botão de cima (clique do meio)");
}

void SelectData(QComboBox* combo, const QVariant& data) {
    const QSignalBlocker blocker(combo);
    const int index = combo->findData(data);
    combo->setCurrentIndex(index < 0 ? 0 : index);
}

} // namespace

InputPreferencesPage::InputPreferencesPage(const InputSettings& current, QWidget* parent)
    : QWidget(parent), edited_(current) {
    auto* layout = new QVBoxLayout(this);

    auto* modifiers_box = new QGroupBox(UiText::tr("Teclas modificadoras"), this);
    auto* modifiers_form = new QFormLayout(modifiers_box);
    auto* modifiers_note = new QLabel(
        UiText::tr("Escolha a tecla de cada função, ou Nenhuma para desligar. A mesma tecla pode servir a "
        "funções que nunca valem juntas (ex.: Shift na reta do pincel e no somar da seleção)."),
        modifiers_box);
    modifiers_note->setWordWrap(true);
    modifiers_form->addRow(modifiers_note);
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        const auto function = static_cast<ModifierFunction>(i);
        auto* combo = new QComboBox(modifiers_box);
        for (size_t k = 0; k < kModifierKeyCount; ++k) {
            const auto key = static_cast<ModifierKey>(k);
            if (ModifierKeyAllowed(function, key)) {
                combo->addItem(UiText::tr(KeyLabel(key)), static_cast<int>(k));
            }
        }
        modifier_combos_[i] = combo;
        modifiers_form->addRow(UiText::tr(FunctionLabel(function)), combo);
        connect(combo, &QComboBox::activated, this, [this, function, combo](int) {
            TryAssignModifier(function, static_cast<ModifierKey>(combo->currentData().toInt()));
        });
    }
    layout->addWidget(modifiers_box);

    auto* pen_box = new QGroupBox(UiText::tr("Botões da caneta"), this);
    auto* pen_form = new QFormLayout(pen_box);
    auto* pen_note = new QLabel(
        UiText::tr("Para os botões laterais funcionarem aqui, deixe-os no driver da mesa como clique direito "
        "e clique do meio (o padrão da maioria das mesas). O botão lateral nunca pinta."),
        pen_box);
    pen_note->setWordWrap(true);
    pen_form->addRow(pen_note);
    for (size_t i = 0; i < kPenButtonCount; ++i) {
        const auto button = static_cast<PenButton>(i);
        auto* row = new QWidget(pen_box);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 0, 0, 0);
        auto* action = new QComboBox(row);
        for (size_t a = 0; a < kPenButtonActionCount; ++a) {
            action->addItem(UiText::tr(PenActionLabel(static_cast<PenButtonAction>(a))),
                            static_cast<int>(a));
        }
        auto* shortcut = new QComboBox(row);
        for (const auto& info : AllShortcutActions()) {
            shortcut->addItem(QStringLiteral("%1 — %2").arg(UiText::tr(CategoryLabel(info.category)),
                                                         UiText::tr(info.label)),
                              QString::fromUtf8(info.key));
        }
        row_layout->addWidget(action);
        row_layout->addWidget(shortcut, 1);
        pen_action_combos_[i] = action;
        pen_shortcut_combos_[i] = shortcut;
        pen_form->addRow(UiText::tr(PenButtonLabel(button)), row);
        connect(action, &QComboBox::activated, this, [this, button](int) { CommitPenButton(button); });
        connect(shortcut, &QComboBox::activated, this, [this, button](int) { CommitPenButton(button); });
    }
    layout->addWidget(pen_box);
    BuildBrushDragBox(layout);
    BuildHeavyStrokeBox(layout);

    // F59 — fora do Windows o Qt não oferece escolha de API; a caixa some, mas o valor continua no
    // settings.bin (o mesmo arquivo em qualquer plataforma).
    wintab_check_ = new QCheckBox(
        UiText::tr("Usar WinTab (para mesas sem \"Enable Windows Ink\" no driver)"), this);
    wintab_check_->setToolTip(
        UiText::tr("Marque se a pressão da caneta não funciona com \"Enable Windows Ink\" desmarcado no "
        "driver da mesa. O Qt passa a ler a mesa por WinTab em vez de Windows Ink."));
#if !defined(Q_OS_WIN)
    wintab_check_->hide();
#endif
    layout->addWidget(wintab_check_);
    connect(wintab_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.use_wintab = checked; });

    auto* footer = new QHBoxLayout();
    auto* reset = new QPushButton(UiText::tr("Restaurar teclas e botões padrão"), this);
    footer->addWidget(reset);
    footer->addStretch(1);
    layout->addLayout(footer);
    layout->addStretch(1);
    connect(reset, &QPushButton::clicked, this, &InputPreferencesPage::ResetKeysAndButtons);

    RefreshAll();
}

// O traço pesado está à vista em outra aba: este botão não mexe nele.
void InputPreferencesPage::ResetKeysAndButtons() {
    InputSettings factory;
    factory.stroke_queue = edited_.stroke_queue;
    factory.stroke_worker = edited_.stroke_worker;
    SetSettings(factory);
}

void InputPreferencesPage::BuildHeavyStrokeBox(QVBoxLayout* layout) {
    heavy_stroke_box_ = new QGroupBox(UiText::tr("Traço pesado"), this);
    auto* box_layout = new QVBoxLayout(heavy_stroke_box_);
    layout->addWidget(heavy_stroke_box_);
    stroke_queue_check_ = new QCheckBox(UiText::tr("Não prender o cursor nem a janela"), heavy_stroke_box_);
    stroke_queue_check_->setToolTip(
        UiText::tr("Com um pincel mais lento que a caneta, os movimentos ficam guardados e são pintados em "
        "seguida: o cursor acompanha a caneta e a janela continua respondendo, com o traço "
        "aparecendo um pouco atrasado. Desmarque para pintar cada movimento na hora: o cursor e a "
        "janela esperam o traço. O resultado do traço é o mesmo nos dois casos."));
    box_layout->addWidget(stroke_queue_check_);
    connect(stroke_queue_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.stroke_queue = checked; });

    stroke_worker_check_ = new QCheckBox(
        UiText::tr("Pincel de pigmento em segundo plano (experimental)"), heavy_stroke_box_);
    stroke_worker_check_->setToolTip(
        UiText::tr("Com o Óleo Real e os outros pincéis de pigmento, o traço é calculado em segundo plano: uma "
        "faixa cinza mostra o gesto na hora e a tinta de verdade vai entrando aos poucos. O cursor e "
        "a janela não esperam o pincel; dar zoom, mover a vista e riscar outro traço não travam. "
        "Teclas, cliques fora da folha e outras ferramentas esperam a pincelada terminar. É uma "
        "experiência: não vale em sala, com simetria, máscara, régua ou perspectiva. O resultado do "
        "traço é o mesmo."));
    box_layout->addWidget(stroke_worker_check_);
    connect(stroke_worker_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.stroke_worker = checked; });
}

void InputPreferencesPage::BuildBrushDragBox(QVBoxLayout* layout) {
    auto* box = new QGroupBox(UiText::tr("Ctrl+Alt + arrastar (pincel)"), this);
    auto* form = new QFormLayout(box);
    auto* note = new QLabel(
        UiText::tr("Com uma ferramenta de pincel, segure Ctrl+Alt e arraste: a vertical muda o tamanho e a "
        "horizontal a densidade. Nada é pintado; soltar confirma."),
        box);
    note->setWordWrap(true);
    form->addRow(note);

    brush_drag_size_combo_ = new QComboBox(box);
    brush_drag_size_combo_->addItem(UiText::tr("Para cima"), false);
    brush_drag_size_combo_->addItem(UiText::tr("Para baixo"), true);
    form->addRow(UiText::tr("O tamanho aumenta ao arrastar"), brush_drag_size_combo_);
    brush_drag_density_combo_ = new QComboBox(box);
    brush_drag_density_combo_->addItem(UiText::tr("Para a direita"), false);
    brush_drag_density_combo_->addItem(UiText::tr("Para a esquerda"), true);
    form->addRow(UiText::tr("A densidade aumenta ao arrastar"), brush_drag_density_combo_);
    layout->addWidget(box);

    const auto commit = [this](int) {
        SetBrushDrag(BrushDragSettings{brush_drag_size_combo_->currentData().toBool(),
                                       brush_drag_density_combo_->currentData().toBool()});
    };
    connect(brush_drag_size_combo_, &QComboBox::activated, this, commit);
    connect(brush_drag_density_combo_, &QComboBox::activated, this, commit);
}

void InputPreferencesPage::SetBrushDrag(const BrushDragSettings& brush_drag) {
    edited_.brush_drag = brush_drag;
    RefreshAll();
}

void InputPreferencesPage::SetUseWinTab(bool use_wintab) {
    edited_.use_wintab = use_wintab;
    RefreshAll();
}

void InputPreferencesPage::SetStrokeQueue(bool stroke_queue) {
    edited_.stroke_queue = stroke_queue;
    RefreshAll();
}

void InputPreferencesPage::SetStrokeWorker(bool stroke_worker) {
    edited_.stroke_worker = stroke_worker;
    RefreshAll();
}

void InputPreferencesPage::SetSettings(const InputSettings& settings) {
    edited_ = settings;
    RefreshAll();
}

bool InputPreferencesPage::TryAssignModifier(ModifierFunction function, ModifierKey key) {
    const auto conflict = FindModifierConflict(edited_, function, key);
    if (!ModifierKeyAllowed(function, key) || conflict) {
        RefreshAll();
        if (conflict) {
            emit assignmentRefused(UiText::tr("%1 já é usado por “%2”. Troque a tecla de lá "
                                                  "primeiro (ou escolha Nenhuma).")
                                       .arg(UiText::tr(KeyLabel(key)),
                                            UiText::tr(FunctionLabel(*conflict))));
        }
        return false;
    }
    edited_.modifiers[static_cast<size_t>(function)] = key;
    RefreshAll();
    return true;
}

void InputPreferencesPage::SetPenButton(PenButton button, const PenButtonBinding& binding) {
    PenButtonBinding sane = binding;
    if (sane.action != PenButtonAction::Shortcut) {
        sane.shortcut_key.clear();
    } else if (sane.shortcut_key.empty() || !ShortcutActionFromKey(sane.shortcut_key)) {
        sane.shortcut_key = AllShortcutActions().front().key;
    }
    edited_.pen_buttons[static_cast<size_t>(button)] = sane;
    RefreshAll();
}

void InputPreferencesPage::CommitPenButton(PenButton button) {
    const size_t i = static_cast<size_t>(button);
    PenButtonBinding binding;
    binding.action = static_cast<PenButtonAction>(pen_action_combos_[i]->currentData().toInt());
    binding.shortcut_key = pen_shortcut_combos_[i]->currentData().toString().toStdString();
    SetPenButton(button, binding);
}

void InputPreferencesPage::RefreshAll() {
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        SelectData(modifier_combos_[i], static_cast<int>(edited_.modifiers[i]));
    }
    for (size_t i = 0; i < kPenButtonCount; ++i) {
        const PenButtonBinding& binding = edited_.pen_buttons[i];
        SelectData(pen_action_combos_[i], static_cast<int>(binding.action));
        SelectData(pen_shortcut_combos_[i], QString::fromStdString(binding.shortcut_key));
        pen_shortcut_combos_[i]->setVisible(binding.action == PenButtonAction::Shortcut);
    }
    SelectData(brush_drag_size_combo_, edited_.brush_drag.down_grows_size);
    SelectData(brush_drag_density_combo_, edited_.brush_drag.left_raises_density);
    {
        const QSignalBlocker blocker(wintab_check_);
        wintab_check_->setChecked(edited_.use_wintab);
    }
    {
        const QSignalBlocker blocker(stroke_queue_check_);
        stroke_queue_check_->setChecked(edited_.stroke_queue);
    }
    {
        const QSignalBlocker blocker(stroke_worker_check_);
        stroke_worker_check_->setChecked(edited_.stroke_worker);
    }
}

QComboBox* InputPreferencesPage::ModifierCombo(ModifierFunction function) const {
    return modifier_combos_[static_cast<size_t>(function)];
}

QComboBox* InputPreferencesPage::PenActionCombo(PenButton button) const {
    return pen_action_combos_[static_cast<size_t>(button)];
}

QComboBox* InputPreferencesPage::PenShortcutCombo(PenButton button) const {
    return pen_shortcut_combos_[static_cast<size_t>(button)];
}

} // namespace Draw
