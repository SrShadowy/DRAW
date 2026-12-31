#pragma once

// As cinco abas da esquerda: Estrutura, Peças, Ação, Cor e Medidas. O visual de cada uma está em
// forms/; Estrutura e Cor têm lógica própria e arquivo próprio.

#include "creator_model.hpp"
#include <QWidget>

class QStackedWidget;

namespace Draw::Creator {

class Segmented;
class StructurePage;

class CreatorTabs : public QWidget {
    Q_OBJECT

public:
    explicit CreatorTabs(Model& model, QWidget* parent = nullptr);
    // As de fábrica e as salvas; quem grava ou apaga uma chama de novo.
    void RefreshGallery();
    void setCurrentIndex(int index);
    [[nodiscard]] int count() const;

signals:
    void deleteRequested(const QString& name);

private:
    void AddPage(QWidget* page);
    [[nodiscard]] QWidget* MakePieces();
    [[nodiscard]] QWidget* MakeBehaviour();
    [[nodiscard]] QWidget* MakeMeasures();

    Model& model_;
    Segmented* picker_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    StructurePage* structure_ = nullptr;
};

} // namespace Draw::Creator
