#pragma once

#include <QWidget>

#include <QScrollArea>

class QLabel;
class QVBoxLayout;

namespace Draw {

// Uma parte do painel de ferramentas (Estabilizador, Básico, Mais). Nasce dentro do painel; a
// janela principal a tira de lá (DetachIntoScrollArea) e a põe num painel próprio, que o usuário
// move, põe em abas, solta ou fecha. Dentro do painel, sem opções para a ferramenta ativa, a parte
// some como antes; num painel próprio, mostra um aviso e o painel fica no lugar.
class ToolPanelPage : public QWidget {
    Q_OBJECT

public:
    explicit ToolPanelPage(const QString& empty_text, QWidget* parent = nullptr);

    [[nodiscard]] QVBoxLayout* ContentLayout() const noexcept { return content_layout_; }
    void SetActive(bool active);
    [[nodiscard]] bool IsActive() const noexcept { return active_; }
    [[nodiscard]] bool IsDetached() const noexcept { return detached_; }
    [[nodiscard]] QLabel* EmptyLabel() const noexcept { return empty_label_; }   // testes

    // Área com rolagem que contém a parte, para um QDockWidget (que fica dono dela no setWidget).
    // Quem chama já tirou a parte do layout do painel.
    [[nodiscard]] QWidget* DetachIntoScrollArea();

private:
    QWidget* content_ = nullptr;
    QVBoxLayout* content_layout_ = nullptr;
    QLabel* empty_label_ = nullptr;
    bool active_ = true;
    bool detached_ = false;

    void ApplyActive();
};

// Área com rolagem que pede a altura do conteúdo: os painéis empilhados nascem com a altura que
// precisam (o QScrollArea comum pede uma altura fixa pequena) e só rolam quando falta espaço.
class ContentSizedScrollArea : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    [[nodiscard]] QSize sizeHint() const override;
};

} // namespace Draw
