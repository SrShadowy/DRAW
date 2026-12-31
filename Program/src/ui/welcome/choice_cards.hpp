#pragma once

#include <QIcon>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QGridLayout;

namespace Draw {

// Cartões de escolha única, em grade: figura em cima, nome embaixo.
class ChoiceCards : public QWidget {
    Q_OBJECT

public:
    ChoiceCards(int columns, const QSize& picture, QWidget* parent = nullptr);

    // O mesmo `key` de novo troca a figura e o nome do cartão que já existe.
    void SetCard(const QString& key, const QString& name, const QIcon& picture = {});
    // Chave que não existe: nenhum fica marcado.
    void Select(const QString& key);
    [[nodiscard]] QString Selected() const;

signals:
    void picked(const QString& key);

private:
    int columns_;
    QSize picture_;
    QGridLayout* grid_;
    QButtonGroup* group_;
};

} // namespace Draw
