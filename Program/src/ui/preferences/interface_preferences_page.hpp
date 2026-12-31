#pragma once

#include "../theme/theme_spec.hpp"
#include <QString>
#include <QWidget>
#include <memory>

class QListWidget;

namespace Ui {
class InterfacePreferencesPage;
}

namespace Draw {

namespace Zones {
struct InterfaceSpec;
}

// F67 — Preferências → Interface: os painéis de sempre, as quatro de fábrica e as que o usuário
// criou. Só guarda a escolha; quem grava e monta é o diálogo, no OK. O visual da página está em
// interface_preferences_page.ui.
class InterfacePreferencesPage : public QWidget {
    Q_OBJECT

public:
    // `chosen`: o pedido gravado (vazio = painéis). `zones_on`: a janela já está montada por zonas.
    InterfacePreferencesPage(const QString& chosen, bool zones_on, QWidget* parent = nullptr);
    ~InterfacePreferencesPage() override;

    void Select(const QString& request);
    [[nodiscard]] QString Selected() const;
    [[nodiscard]] bool Changed() const { return Selected() != chosen_; }
    // Pintar o DRAW com as cores da interface escolhida, em vez do tema da pessoa.
    [[nodiscard]] bool UsesColors() const;
    void SetUsesColors(bool on);
    [[nodiscard]] bool ColorsOptionChanged() const { return UsesColors() != used_colors_; }
    [[nodiscard]] QListWidget* List() const noexcept;

signals:
    void creatorRequested(const QString& request);   // criar ou editar a partir da escolhida
    void colorsChanged();   // a opção mudou, ou a escolhida mudou com ela ligada

private:
    void Fill();
    void Refill();
    void AddChoice(const Zones::InterfaceSpec& spec, const QString& name, const QString& request);
    void ShowDetails();

    std::unique_ptr<Ui::InterfacePreferencesPage> ui_;
    QString chosen_;
    bool zones_on_ = false;
    ThemeSpec own_theme_;        // para a miniatura dos painéis, com as cores da interface na tela
    bool used_colors_ = false;   // como estava ao abrir
};

} // namespace Draw
