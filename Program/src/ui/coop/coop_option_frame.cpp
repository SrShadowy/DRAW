#include "coop_option_frame.hpp"
#include "../theme/project/coop_theme.hpp"

#include <QEvent>
#include <QFrame>
#include <QMouseEvent>
#include <QRadioButton>

namespace Draw {

namespace {

class ClickAnywhere final : public QObject {
public:
    ClickAnywhere(QFrame& frame, QRadioButton& radio) : QObject(&frame), radio_(radio) {
        frame.installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::MouseButtonPress &&
            static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
            radio_.setFocus(Qt::MouseFocusReason);
            radio_.setChecked(true);
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QRadioButton& radio_;
};

} // namespace

void MakeOptionFrame(QFrame& frame, QRadioButton& radio) {
    new ClickAnywhere(frame, radio);
    QObject::connect(&radio, &QRadioButton::toggled, &frame,
                     [&frame](bool on) { ThemeProject::CoopTheme::SetChosen(&frame, on); });
    ThemeProject::CoopTheme::SetChosen(&frame, radio.isChecked());
}

} // namespace Draw
