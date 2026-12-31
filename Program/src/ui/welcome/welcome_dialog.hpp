#pragma once

#include "../../io/user_settings_language_io.hpp"
#include "../preferences/theme_preview_session.hpp"
#include <QDialog>
#include <QString>
#include <memory>

namespace Ui {
class WelcomeDialog;
}

namespace Draw {

class ChoiceCards;

struct WelcomeChoices {
    UiLanguage language = UiLanguage::Unset;
    QString interface;       // o pedido que InstallInterface entende; vazio = os painéis de sempre
};

// Boas-vindas em quatro passos: idioma, claro ou escuro, interface e a Sumi. O idioma e as cores
// mudam a própria tela na hora; nada vai para o disco aqui (quem abriu grava o que quiser).
class WelcomeDialog : public QDialog {
    Q_OBJECT

public:
    enum class Step { Language, Theme, Interface, Start };

    explicit WelcomeDialog(const WelcomeChoices& current, QWidget* parent = nullptr);
    ~WelcomeDialog() override;

    [[nodiscard]] WelcomeChoices Choices() const;
    [[nodiscard]] Step CurrentStep() const;
    void GoTo(Step step);

    void PreviewTheme(const ThemeSpec& spec);
    // Sem isto, o tema volta ao que era quando a tela fecha.
    [[nodiscard]] bool SaveTheme(QString* error);
    // Escolheu um tema diferente do que estava na tela.
    [[nodiscard]] bool PickedTheme() const { return theme_.HasChanges(); }

protected:
    void changeEvent(QEvent* event) override;

private:
    void BuildCards();
    void ConnectButtons();
    void FillTexts();
    void FillThemeCards();
    void FillInterfaceCards();
    void ShowInterfaceDetails();
    void ShowStep();
    void ShowHeader(Step step);
    void MarkDots(int step);

    std::unique_ptr<Ui::WelcomeDialog> ui_;
    ThemePreviewSession theme_;
    QString own_interface_;   // a criada pelo usuário não tem cartão: sem escolha nova, fica ela
    ChoiceCards* languages_ = nullptr;
    ChoiceCards* themes_ = nullptr;
    ChoiceCards* interfaces_ = nullptr;
};

} // namespace Draw
