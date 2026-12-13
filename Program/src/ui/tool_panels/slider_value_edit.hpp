#pragma once

#include <QLineEdit>
#include <QString>
#include <functional>

namespace Draw {

// Largura da caixa: cabe "5000" (o maior tamanho de pincel) e "2.5" com folga para o cursor.
inline constexpr int kSliderValueBoxWidthPx = 58;

// F47 — caixa do valor de uma linha de slider: mostra o número e aceita digitar outro.
// Enter ou sair da caixa aplica; Esc, texto vazio ou inválido volta ao valor de antes. Depois de
// aplicar ou cancelar o foco sai da caixa, para os atalhos do teclado voltarem a valer no canvas.
class SliderValueEdit : public QLineEdit {
public:
    // Recebe o texto digitado e aplica. false = não é um valor válido (a caixa volta ao de antes).
    using Commit = std::function<bool(const QString&)>;

    SliderValueEdit(QWidget* parent, Commit commit);
    void SetCommit(Commit commit);

    // Número digitado com vírgula ou ponto. false = vazio ou não é número.
    [[nodiscard]] static bool ParseNumber(const QString& text, double& out);

protected:
    void focusInEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void Finish();

    Commit commit_;
    QString text_before_edit_;
    bool editing_ = false;
};

} // namespace Draw
