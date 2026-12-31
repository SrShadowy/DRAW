#pragma once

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
    [[nodiscard]] QListWidget* List() const noexcept;

signals:
    void creatorRequested(const QString& request);   // criar ou editar a partir da escolhida

private:
    void Fill();
    void AddChoice(const Zones::InterfaceSpec& spec, const QString& name, const QString& request);
    void ShowDetails();

    std::unique_ptr<Ui::InterfacePreferencesPage> ui_;
    QString chosen_;
    bool zones_on_ = false;
};

} // namespace Draw
