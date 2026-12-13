#include "slider_value_edit.hpp"
#include <QFocusEvent>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QTimer>
#include <utility>

namespace Draw {

namespace {

// Dígitos com no máximo um separador decimal (vírgula ou ponto). Letras nem entram na caixa.
constexpr char kNumberPattern[] = "[0-9]*[.,]?[0-9]*";

} // namespace

SliderValueEdit::SliderValueEdit(QWidget* parent, Commit commit)
    : QLineEdit(parent), commit_(std::move(commit)) {
    setFixedWidth(kSliderValueBoxWidthPx);
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    // Só recebe foco por clique: Tab e a roda não param nela no meio do painel.
    setFocusPolicy(Qt::ClickFocus);
    setValidator(new QRegularExpressionValidator(QRegularExpression(kNumberPattern), this));
    connect(this, &QLineEdit::editingFinished, this, [this]() { Finish(); });
    connect(this, &QLineEdit::returnPressed, this, [this]() { clearFocus(); });
}

void SliderValueEdit::SetCommit(Commit commit) {
    commit_ = std::move(commit);
}

bool SliderValueEdit::ParseNumber(const QString& text, double& out) {
    QString clean = text.trimmed();
    clean.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double value = clean.toDouble(&ok);
    if (!ok) {
        return false;
    }
    out = value;
    return true;
}

void SliderValueEdit::focusInEvent(QFocusEvent* event) {
    QLineEdit::focusInEvent(event);
    text_before_edit_ = text();
    editing_ = true;
    // O clique que deu o foco posiciona o cursor depois deste evento: selecionar na volta ao laço.
    QTimer::singleShot(0, this, &QLineEdit::selectAll);
}

void SliderValueEdit::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        setText(text_before_edit_);
        editing_ = false;
        clearFocus();
        return;
    }
    QLineEdit::keyPressEvent(event);
}

void SliderValueEdit::Finish() {
    if (!editing_) {
        return;
    }
    editing_ = false;
    const QString typed = text();
    if (typed == text_before_edit_) {
        return;
    }
    if (!commit_ || !commit_(typed)) {
        setText(text_before_edit_);
    }
}

} // namespace Draw
