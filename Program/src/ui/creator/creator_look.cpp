#include "creator_look.hpp"
#include "../common/border_rect.hpp"

#include <QButtonGroup>
#include <QConicalGradient>
#include <QFile>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>

namespace Draw::Creator {

namespace {

constexpr QSize kSwitch(36, 20);
constexpr int kKnobGapPx = 3;
constexpr int kSwatchPx = 32;
constexpr int kSwatchRingPx = 2;
constexpr int kRainbowSteps = 6;   // uma cor pura a cada 60° do círculo

// Recurso embutido: só falta se o arquivo sair do CMakeLists.
QString StyleText() {
    QFile file(QStringLiteral(":/creator/creator.qss"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

QString CreatorStyle() {
    QString style = StyleText();
    // Os nomes longos primeiro: "@ink" é o começo de "@ink2".
    const std::pair<const char*, const char*> tokens[] = {
        {"@softink", Look::kSoftInk}, {"@accent", Look::kAccent}, {"@raised", Look::kRaised},
        {"@panel", Look::kPanel},     {"@soft", Look::kSoft},     {"@ink2", Look::kInk2},
        {"@line", Look::kLine},       {"@bar", Look::kBar},       {"@ink", Look::kInk}};
    for (const auto& [token, color] : tokens) {
        style.replace(QLatin1String(token), QLatin1String(color));
    }
    return style;
}

void Dress(QWidget& part, const char* background) {
    part.setAttribute(Qt::WA_StyledBackground);
    // O fundo vem primeiro: as regras de botão e de texto, depois, ganham dele.
    part.setStyleSheet(CreatorStyle().replace(QStringLiteral("QWidget { background: %1;").arg(QLatin1String(Look::kPanel)),
                                              QStringLiteral("QWidget { background: %1;").arg(QLatin1String(background))));
}

Segmented::Segmented(const QStringList& options, QWidget* parent, bool compact)
    : QWidget(parent), group_(new QButtonGroup(this)) {
    setObjectName(QStringLiteral("segmented"));
    setAttribute(Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(3, 3, 3, 3);
    row->setSpacing(2);
    for (int i = 0; i < options.size(); ++i) {
        auto* button = new QPushButton(options[i], this);
        button->setProperty("role", "segment");
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        group_->addButton(button, i);
        row->addWidget(button, compact ? 0 : 1);
    }
    connect(group_, &QButtonGroup::idClicked, this, &Segmented::picked);
}

void Segmented::SetCurrent(int index) {
    if (QAbstractButton* button = group_->button(index)) {
        button->setChecked(true);
    }
}

int Segmented::Current() const {
    return group_->checkedId();
}

void Segmented::Pick(int index) {
    if (QAbstractButton* button = group_->button(index)) {
        button->click();
    }
}

void Segmented::SetHint(int index, const QString& hint) {
    if (QAbstractButton* button = group_->button(index)) {
        button->setToolTip(hint);
    }
}

void Segmented::SetText(int index, const QString& text) {
    if (QAbstractButton* button = group_->button(index)) {
        button->setText(text);
    }
}

Switch::Switch(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(kSwitch);
}

QSize Switch::sizeHint() const {
    return kSwitch;
}

void Switch::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(isChecked() ? Look::kAccent : Look::kLine));
    const double round = kSwitch.height() / 2;
    painter.drawRoundedRect(rect(), round, round);
    const int knob = height() - 2 * kKnobGapPx;
    painter.setBrush(Qt::white);
    painter.drawEllipse(isChecked() ? width() - knob - kKnobGapPx : kKnobGapPx, kKnobGapPx, knob, knob);
    if (hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QColor(Look::kSoftInk));
        painter.drawRoundedRect(BorderRect(rect()), round, round);
    }
}

Swatch::Swatch(const QColor& color, const QString& name, QWidget* parent) : QAbstractButton(parent), color_(color) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(name);
    setAccessibleName(name);
    setFixedSize(sizeHint());
}

QSize Swatch::sizeHint() const {
    return {kSwatchPx, kSwatchPx};
}

void Swatch::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF whole = QRectF(rect()).adjusted(1, 1, -1, -1);
    if (color_.isValid()) {
        painter.setBrush(color_);
    } else {
        QConicalGradient rainbow(whole.center(), 0);
        for (int step = 0; step <= kRainbowSteps; ++step) {
            rainbow.setColorAt(double(step) / kRainbowSteps, QColor::fromHsvF(float(step % kRainbowSteps) / kRainbowSteps, 1, 1));
        }
        painter.setBrush(rainbow);
    }
    painter.setPen(Qt::NoPen);
    const int gap = 2 * kSwatchRingPx;
    painter.drawEllipse(whole.adjusted(gap, gap, -gap, -gap));
    if (isChecked() || hasFocus()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(Look::kInk), kSwatchRingPx));
        painter.drawEllipse(whole);
    }
}

} // namespace Draw::Creator
