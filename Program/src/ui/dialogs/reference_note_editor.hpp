#pragma once

#include "reference_item.hpp"
#include <QPlainTextEdit>
#include <QTextDocument>
#include <functional>
#include <utility>

namespace Draw {

// Escrever na nota. É só o texto, transparente, por cima da folha que já está desenhada: quem o abre
// pinta a folha sem o texto e muda a altura dela a cada tecla (`typed`), então nada pula ao entrar e
// ao sair. Clicar fora, Esc ou Ctrl+Enter guarda.
class ReferenceNoteEditor : public QPlainTextEdit {
public:
    using Told = std::function<void(const QString&)>;

    // `shown`: a nota como aparece dentro de `parent`.
    ReferenceNoteEditor(QWidget* parent, const ReferenceItem& shown, Told typed, Told done)
        : QPlainTextEdit(shown.note, parent), typed_(std::move(typed)), done_(std::move(done)) {
        setObjectName(QStringLiteral("referenceNoteEditor"));
        setStyleSheet(QStringLiteral("QPlainTextEdit { background: transparent; color: %1; border: none; margin: 0; padding: 0; }")
                          .arg(ReferenceNoteInk().name()));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        document()->setDocumentMargin(0);
        document()->setUseDesignMetrics(true);   // letras no lugar exato, como na folha pintada
        Follow(shown);
        show();
        raise();
        setFocus();
        selectAll();
        connect(this, &QPlainTextEdit::textChanged, this, [this]() {
            if (typed_ && done_) {
                typed_(toPlainText());
            }
        });
    }

    // A folha mudou de lugar, de altura ou de zoom.
    void Follow(const ReferenceItem& shown) {
        setGeometry(ReferenceNoteRoom(shown).toAlignedRect());
        if (std::exchange(scale_, shown.scale) != shown.scale) {
            UseNoteFont();
        }
    }

protected:
    // Ao aparecer, a letra do tema entra no lugar da nossa.
    void changeEvent(QEvent* event) override {
        QPlainTextEdit::changeEvent(event);
        if (scale_ > 0 && (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
            UseNoteFont();
        }
    }
    void focusOutEvent(QFocusEvent* event) override {
        QPlainTextEdit::focusOutEvent(event);
        if (event->reason() != Qt::PopupFocusReason) {   // o menu de copiar e colar não fecha
            Finish();
        }
    }
    void keyPressEvent(QKeyEvent* event) override {
        const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
        if (event->key() == Qt::Key_Escape || (enter && event->modifiers().testFlag(Qt::ControlModifier))) {
            Finish();
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }

private:
    void UseNoteFont() { document()->setDefaultFont(ReferenceNoteFont(scale_, logicalDpiY())); }
    void Finish() {
        if (auto done = std::exchange(done_, nullptr)) {
            hide();
            deleteLater();
            done(toPlainText().trimmed());
        }
    }

    Told typed_;
    Told done_;
    double scale_ = 0;
};

} // namespace Draw
