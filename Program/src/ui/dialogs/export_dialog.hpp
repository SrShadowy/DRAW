#pragma once

#include "../../io/user_settings_export_io.hpp"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QRadioButton;

namespace Draw {

// F42 — "Exportar Imagem": formato, fundo transparente (F42a) e imagem inteira ou camada por camada
// (F42b), com quais camadas saem. Começa com a última escolha; o destino é pedido depois.
class ExportDialog : public QDialog {
    Q_OBJECT

public:
    // `has_selection` = há camadas selecionadas no painel (senão "Selecionadas" fica desligado).
    ExportDialog(const ExportSettings& initial, bool has_selection, QWidget* parent = nullptr);

    [[nodiscard]] ExportSettings Settings() const;

private:
    void UpdateEnabled();

    QComboBox* combo_format_ = nullptr;
    QCheckBox* check_transparent_ = nullptr;
    QRadioButton* radio_whole_ = nullptr;
    QRadioButton* radio_layers_ = nullptr;
    QComboBox* combo_scope_ = nullptr;
    bool has_selection_ = false;
};

} // namespace Draw
