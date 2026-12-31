#pragma once

#include "creator_model.hpp"
#include <QWidget>
#include <memory>

namespace Ui {
class CreatorStructurePage;
}

namespace Draw::Creator {

// Aba Estrutura: de qual interface começar e quais zonas ela usa.
class StructurePage : public QWidget {
    Q_OBJECT

public:
    explicit StructurePage(Model& model, QWidget* parent = nullptr);
    ~StructurePage() override;
    void RefreshGallery();

signals:
    void deleteRequested(const QString& name);

private:
    void AddZone(ZoneId id);
    [[nodiscard]] QWidget* MakeGalleryCard(const InterfaceSpec& spec);

    Model& model_;
    std::unique_ptr<Ui::CreatorStructurePage> ui_;
};

} // namespace Draw::Creator
