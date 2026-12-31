#pragma once

#include "creator_model.hpp"
#include <QWidget>
#include <memory>

namespace Ui {
class CreatorColorPage;
}

namespace Draw::Creator {

// Aba Cor: tema pronto, destaque, fundo e o editor com todas as cores.
class ColorPage : public QWidget {
    Q_OBJECT

public:
    explicit ColorPage(Model& model, QWidget* parent = nullptr);
    ~ColorPage() override;

private:
    void AddThemes();
    void AddAccents();
    void AddTints();
    void BindLightness();
    void ShowReadable();
    void OfferColorsToDraw();
    void SetBackground(const QColor& color);
    void EditAllColors();
    void PickAccent();
    // O fundo de agora: o escolhido ou o do tema.
    [[nodiscard]] QColor Background() const;

    Model& model_;
    std::unique_ptr<Ui::CreatorColorPage> ui_;
};

} // namespace Draw::Creator
