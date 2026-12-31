#include "creator_controls.hpp"
#include "ui_creator_value_row.h"

#include "../common/ui_text.hpp"
#include "creator_look.hpp"
#include <QSignalBlocker>
#include <QToolButton>

namespace Draw::Creator {

using namespace Draw::Zones;

QToolButton* MakeCard(const QString& name, const QIcon& icon, const QSize& size, QWidget* parent) {
    auto* card = new QToolButton(parent);
    card->setProperty("role", "card");
    card->setText(name);
    card->setIcon(icon);
    card->setIconSize(size);
    card->setCheckable(true);
    card->setCursor(Qt::PointingHandCursor);
    card->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return card;
}

QWidget* MakeModePicker(Model& model, ZoneId zone, QWidget* parent) {
    QStringList names;
    for (int i = 0; i < kModeCount; ++i) {
        names << ModeName(static_cast<ZoneMode>(i));
    }
    auto* picker = new Segmented(names, parent);
    for (int i = 0; i < kModeCount; ++i) {
        picker->SetHint(i, ModeHint(static_cast<ZoneMode>(i)));
    }
    const auto show = [picker, zone, &model]() {
        picker->SetCurrent(static_cast<int>(model.Spec().At(zone).mode));
    };
    QObject::connect(picker, &Segmented::picked, &model, [&model, zone](int index) {
        model.Edit([&](InterfaceSpec& s) { s.At(zone).mode = static_cast<ZoneMode>(index); });
    });
    QObject::connect(&model, &Model::changed, picker, show);
    picker->setAccessibleName(UiText::tr("Comportamento de %1").arg(ZoneName(zone)));
    show();
    return picker;
}

QWidget* MakeValueRow(Model& model, const QString& name, const Range& range,
                      const std::function<int(const InterfaceSpec&)>& read,
                      const std::function<void(InterfaceSpec&, int)>& write, QWidget* parent) {
    auto* host = new QWidget(parent);
    Ui::CreatorValueRow row;
    row.setupUi(host);
    row.name->setText(name);
    QSlider* slider = row.valueSlider;
    slider->setAccessibleName(name);
    slider->setRange(range.minimum, range.maximum);
    const QString suffix = QString::fromLatin1(range.suffix);
    const auto show = [slider, number = row.number, suffix, read, &model]() {
        const QSignalBlocker quiet(slider);
        slider->setValue(read(model.Spec()));
        number->setText(QString::number(read(model.Spec())) + suffix);
    };
    QObject::connect(slider, &QSlider::sliderPressed, &model, &Model::BeginGesture);
    QObject::connect(slider, &QSlider::sliderReleased, &model, &Model::EndGesture);
    QObject::connect(slider, &QSlider::valueChanged, &model, [&model, write](int value) {
        model.Edit([&](InterfaceSpec& s) { write(s, value); });
    });
    QObject::connect(&model, &Model::changed, host, show);
    show();
    return host;
}

void BindSwitch(Model& model, QAbstractButton& toggle, bool InterfaceSpec::* field) {
    const auto show = [&model, &toggle, field]() {
        const QSignalBlocker quiet(&toggle);
        toggle.setChecked(model.Spec().*field);
        toggle.update();
    };
    QObject::connect(&toggle, &QAbstractButton::toggled, &model, [&model, field](bool on) {
        model.Edit([&](InterfaceSpec& s) { s.*field = on; });
    });
    QObject::connect(&model, &Model::changed, &toggle, show);
    show();
}

} // namespace Draw::Creator
