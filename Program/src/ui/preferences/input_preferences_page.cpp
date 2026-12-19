#include "input_preferences_page.hpp"
#include "../shortcuts/shortcut_actions.hpp"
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
        case ModifierFunction::StraightLine:        return "Reta a partir do último ponto (pincel)";
        case ModifierFunction::TempEyedropper:      return "Conta-gotas enquanto segura";
        case ModifierFunction::Pan:                 return "Mão (mover a tela) enquanto segura";
        case ModifierFunction::DragZoom:            return "Zoom ao arrastar (com a tecla da mão)";
        case ModifierFunction::DragRotate:          return "Girar a vista ao arrastar (com a tecla da mão)";
        case ModifierFunction::TransformKeepAspect: return "Transformar: manter proporção";
        case ModifierFunction::TransformDistort:    return "Transformar: distorcer";
        case ModifierFunction::SelectionAdd:        return "Seleção: somar";
        case ModifierFunction::SelectionSubtract:   return "Seleção: subtrair";
    }
    return "";
}

const char* KeyLabel(ModifierKey key) {
    switch (key) {
        case ModifierKey::None:  return "Nenhuma";
        case ModifierKey::Shift: return "Shift";
        case ModifierKey::Ctrl:  return "Ctrl";
        case ModifierKey::Alt:   return "Alt";
        case ModifierKey::Space: return "Espaço";
    }
    return "";
}

const char* PenActionLabel(PenButtonAction action) {
    switch (action) {
        case PenButtonAction::None:       return "Nenhum";
        case PenButtonAction::Pan:        return "Mão (mover a tela)";
        case PenButtonAction::Eyedropper: return "Conta-gotas";
        case PenButtonAction::EraserHold: return "Borracha enquanto segura";
        case PenButtonAction::DragZoom:   return "Zoom ao arrastar";
        case PenButtonAction::DragRotate: return "Girar a vista ao arrastar";
        case PenButtonAction::Shortcut:   return "Atalho…";
    }
    return "";
}

const char* PenButtonLabel(PenButton button) {
    return button == PenButton::Lower ? "Botão de baixo (clique direito)"
                                      : "Botão de cima (clique do meio)";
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

    auto* modifiers_box = new QGroupBox("Teclas modificadoras", this);
    auto* modifiers_form = new QFormLayout(modifiers_box);
    auto* modifiers_note = new QLabel(
        "Escolha a tecla de cada função, ou Nenhuma para desligar. A mesma tecla pode servir a "
        "funções que nunca valem juntas (ex.: Shift na reta do pincel e no somar da seleção).",
        modifiers_box);
    modifiers_note->setWordWrap(true);
    modifiers_form->addRow(modifiers_note);
    for (size_t i = 0; i < kModifierFunctionCount; ++i) {
        const auto function = static_cast<ModifierFunction>(i);
        auto* combo = new QComboBox(modifiers_box);
        for (size_t k = 0; k < kModifierKeyCount; ++k) {
            const auto key = static_cast<ModifierKey>(k);
            if (ModifierKeyAllowed(function, key)) {
                combo->addItem(QString::fromUtf8(KeyLabel(key)), static_cast<int>(k));
            }
        }
        modifier_combos_[i] = combo;
        modifiers_form->addRow(QString::fromUtf8(FunctionLabel(function)), combo);
        connect(combo, &QComboBox::activated, this, [this, function, combo](int) {
            TryAssignModifier(function, static_cast<ModifierKey>(combo->currentData().toInt()));
        });
    }
    layout->addWidget(modifiers_box);

    auto* pen_box = new QGroupBox("Botões da caneta", this);
    auto* pen_form = new QFormLayout(pen_box);
    auto* pen_note = new QLabel(
        "Para os botões laterais funcionarem aqui, deixe-os no driver da mesa como clique direito "
        "e clique do meio (o padrão da maioria das mesas). O botão lateral nunca pinta.",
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
            action->addItem(QString::fromUtf8(PenActionLabel(static_cast<PenButtonAction>(a))),
                            static_cast<int>(a));
        }
        auto* shortcut = new QComboBox(row);
        for (const auto& info : AllShortcutActions()) {
            shortcut->addItem(QStringLiteral("%1 — %2").arg(QString::fromUtf8(CategoryLabel(info.category)),
                                                         QString::fromUtf8(info.label)),
                              QString::fromUtf8(info.key));
        }
        row_layout->addWidget(action);
        row_layout->addWidget(shortcut, 1);
        pen_action_combos_[i] = action;
        pen_shortcut_combos_[i] = shortcut;
        pen_form->addRow(QString::fromUtf8(PenButtonLabel(button)), row);
        connect(action, &QComboBox::activated, this, [this, button](int) { CommitPenButton(button); });
        connect(shortcut, &QComboBox::activated, this, [this, button](int) { CommitPenButton(button); });
    }
    layout->addWidget(pen_box);
    BuildBrushDragBox(layout);
    BuildStrokeQueueCheck(layout);

    // F59 — fora do Windows o Qt não oferece escolha de API; a caixa some, mas o valor continua no
    // settings.bin (o mesmo arquivo em qualquer plataforma).
    wintab_check_ = new QCheckBox(
        "Usar WinTab (para mesas sem \"Enable Windows Ink\" no driver)", this);
    wintab_check_->setToolTip(
        "Marque se a pressão da caneta não funciona com \"Enable Windows Ink\" desmarcado no "
        "driver da mesa. O Qt passa a ler a mesa por WinTab em vez de Windows Ink.");
#if !defined(Q_OS_WIN)
    wintab_check_->hide();
#endif
    layout->addWidget(wintab_check_);
    connect(wintab_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.use_wintab = checked; });

    auto* footer = new QHBoxLayout();
    auto* reset = new QPushButton("Restaurar teclas e botões padrão", this);
    footer->addWidget(reset);
    footer->addStretch(1);
    layout->addLayout(footer);
    layout->addStretch(1);
    connect(reset, &QPushButton::clicked, this, [this]() { SetSettings(InputSettings{}); });

    RefreshAll();
}

void InputPreferencesPage::BuildStrokeQueueCheck(QVBoxLayout* layout) {
    stroke_queue_check_ = new QCheckBox("Em traço pesado, não prender o cursor nem a janela", this);
    stroke_queue_check_->setToolTip(
        "Com um pincel mais lento que a caneta, os movimentos ficam guardados e são pintados em "
        "seguida: o cursor acompanha a caneta e a janela continua respondendo, com o traço "
        "aparecendo um pouco atrasado. Desmarque para pintar cada movimento na hora: o cursor e a "
        "janela esperam o traço. O resultado do traço é o mesmo nos dois casos.");
    layout->addWidget(stroke_queue_check_);
    connect(stroke_queue_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.stroke_queue = checked; });

    stroke_worker_check_ = new QCheckBox(
        "Experimental: pincel de pigmento em segundo plano (silhueta na hora, tinta aos poucos)", this);
    stroke_worker_check_->setToolTip(
        "Com o Óleo Real e os outros pincéis de pigmento, o traço é calculado em segundo plano: uma "
        "faixa cinza mostra o gesto na hora e a tinta de verdade vai entrando aos poucos. O cursor e "
        "a janela não esperam o pincel; dar zoom, mover a vista e riscar outro traço não travam. "
        "Teclas, cliques fora da folha e outras ferramentas esperam a pincelada terminar. É uma "
        "experiência: não vale em sala, com simetria, máscara, régua ou perspectiva. O resultado do "
        "traço é o mesmo.");
    layout->addWidget(stroke_worker_check_);
    connect(stroke_worker_check_, &QCheckBox::toggled, this,
            [this](bool checked) { edited_.stroke_worker = checked; });
}

void InputPreferencesPage::BuildBrushDragBox(QVBoxLayout* layout) {
    auto* box = new QGroupBox("Ctrl+Alt + arrastar (pincel)", this);
    auto* form = new QFormLayout(box);
    auto* note = new QLabel(
        "Com uma ferramenta de pincel, segure Ctrl+Alt e arraste: a vertical muda o tamanho e a "
        "horizontal a densidade. Nada é pintado; soltar confirma.",
        box);
    note->setWordWrap(true);
    form->addRow(note);

    brush_drag_size_combo_ = new QComboBox(box);
    brush_drag_size_combo_->addItem("Para cima", false);
    brush_drag_size_combo_->addItem("Para baixo", true);
    form->addRow("O tamanho aumenta ao arrastar", brush_drag_size_combo_);
    brush_drag_density_combo_ = new QComboBox(box);
    brush_drag_density_combo_->addItem("Para a direita", false);
    brush_drag_density_combo_->addItem("Para a esquerda", true);
    form->addRow("A densidade aumenta ao arrastar", brush_drag_density_combo_);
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
            emit assignmentRefused(QStringLiteral("%1 já é usado por “%2”. Troque a tecla de lá "
                                                  "primeiro (ou escolha Nenhuma).")
                                       .arg(QString::fromUtf8(KeyLabel(key)),
                                            QString::fromUtf8(FunctionLabel(*conflict))));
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
