#pragma once

#include <QDialog>
#include <QString>
#include <QUrl>
#include <memory>

namespace Ui {
class CoopServerDialog;
}

namespace Draw {

// Escolher o servidor das salas online: o padrão do DRAW ou o de alguém. Formulário em
// coop_server_dialog.ui.
class CoopServerDialog final : public QDialog {
    Q_OBJECT
public:
    explicit CoopServerDialog(const QUrl& current, QWidget* parent = nullptr);
    ~CoopServerDialog() override;

    // Para guardar: vazio = o servidor padrão.
    [[nodiscard]] QString Server() const;

private:
    void DescribeTyped();

    std::unique_ptr<Ui::CoopServerDialog> ui_;
};

} // namespace Draw
