#pragma once

#include <QTabBar>

namespace Draw {

// F11b — barra de abas dos documentos: cada aba carrega ◇ (desacoplar) e × (fechar), com icones
// desenhados pelo programa (UiIcons). O × emite o `tabCloseRequested` padrao do QTabBar,
// entao o fluxo de fechar (perguntar se salva) nao muda.
class DocTabBar : public QTabBar {
    Q_OBJECT

public:
    explicit DocTabBar(QWidget* parent = nullptr);

signals:
    void floatRequested(int index);

protected:
    void tabInserted(int index) override;

private:
    // Indice atual da aba dona dos botoes (abas mudam de posicao ao fechar/inserir).
    [[nodiscard]] int IndexOfButtons(const QWidget* holder) const;
};

} // namespace Draw
