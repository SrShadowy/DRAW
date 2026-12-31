#pragma once

// Controles ligados a um campo da interface, usados por mais de uma página.

#include "creator_model.hpp"
#include <QIcon>

class QAbstractButton;
class QToolButton;
class QWidget;

namespace Draw::Creator {

struct Range {
    int minimum;
    int maximum;
    const char* suffix;
};

// Cartão com figura em cima e nome embaixo; escolhido, ganha a borda.
[[nodiscard]] QToolButton* MakeCard(const QString& name, const QIcon& icon, const QSize& size, QWidget* parent);
// Seletor dos quatro modos de uma zona.
[[nodiscard]] QWidget* MakeModePicker(Model& model, ZoneId zone, QWidget* parent);
// Barra com número. Um arrasto = um passo de desfazer.
[[nodiscard]] QWidget* MakeValueRow(Model& model, const QString& name, const Range& range,
                                    const std::function<int(const InterfaceSpec&)>& read,
                                    const std::function<void(InterfaceSpec&, int)>& write, QWidget* parent);
// Liga um interruptor a um campo sim/não.
void BindSwitch(Model& model, QAbstractButton& toggle, bool InterfaceSpec::* field);

} // namespace Draw::Creator
