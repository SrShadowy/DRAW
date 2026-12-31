#pragma once

#include "creator_model.hpp"
#include <QTreeWidget>

namespace Draw::Creator {

// Todas as peças, por grupo, com o lugar em que cada uma está. Arrastar leva para a interface;
// duplo clique (ou Enter) põe na zona escolhida ou, se já está em uso, mostra onde.
class PieceList : public QTreeWidget {
    Q_OBJECT

public:
    explicit PieceList(Model& model, QWidget* parent = nullptr);
    void Filter(const QString& text);

protected:
    void startDrag(Qt::DropActions actions) override;

private:
    void Refresh();
    void Use(const QTreeWidgetItem& item);

    Model& model_;
};

} // namespace Draw::Creator
