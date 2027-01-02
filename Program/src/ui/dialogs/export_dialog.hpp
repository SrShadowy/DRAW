#pragma once

#include "../../core/canvas/canvas.hpp"
#include "../../io/export_job.hpp"
#include <QColor>
#include <QDialog>
#include <QImage>
#include <QString>
#include <QTimer>
#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;

namespace Draw {

class ExportPreview;

// F42 — "Exportar Imagem" num diálogo só: formato, tamanho, fundo, imagem inteira ou camada por camada,
// nome e pasta, com a prévia ao lado. Exporta em segundo plano, com progresso e cancelar, e diz ali
// mesmo o que gravou e o que falhou. Começa com a última escolha.
class ExportDialog : public QDialog {
    Q_OBJECT

public:
    struct Source {
        CanvasPtr document;               // ShareCanvasSnapshot: o que sai é o de quando o diálogo abriu
        QImage thumbnail;                 // o documento, sem o papel
        QString name;                     // nome de arquivo sugerido
        QString folder;                   // pasta sugerida
        std::vector<int> selected_ids;    // camadas selecionadas no painel
    };

    ExportDialog(const ExportSettings& initial, Source source, QWidget* parent = nullptr);
    ~ExportDialog() override;

    [[nodiscard]] ExportSettings Settings() const;
    // A exportação que o botão faria agora.
    [[nodiscard]] ExportJob Job() const;
    [[nodiscard]] bool IsExporting() const noexcept { return control_ != nullptr; }
    // Alguma exportação começou: a escolha vale como a última.
    [[nodiscard]] bool HasExported() const noexcept { return has_exported_; }

public slots:
    // Pergunta antes de sobrescrever e começa. Cancelar ou fechar durante a exportação só a interrompe: o
    // diálogo fica para dizer o que já tinha sido gravado.
    void StartExport();
    void reject() override;

private:
    void BuildImageOptions(const ExportSettings& initial);
    void BuildDocumentOptions(const ExportSettings& initial);
    void ReadDocumentOptions(ExportSettings& settings) const;
    void ShowDocumentOptions(ExportFormat format);
    void BuildLayerOptions(const ExportSettings& initial);
    void BuildDestination();
    void SyncSizeFrom(const QSpinBox* edited);
    void UpdateState();
    void GrowToFit();
    void ChooseFolder();
    [[nodiscard]] bool ConfirmStart(const ExportJob& job);
    void ShowProgress();
    void FinishExport(const ExportOutcome& outcome, const QString& folder);

    Source source_;
    ExportPreview* preview_ = nullptr;
    QFormLayout* form_ = nullptr;
    QHBoxLayout* size_row_ = nullptr;
    QWidget* options_ = nullptr;   // tudo o que se escolhe: desligado durante a exportação
    QComboBox* combo_format_ = nullptr;
    QSpinBox* spin_quality_ = nullptr;
    QSpinBox* spin_percent_ = nullptr;
    QSpinBox* spin_width_ = nullptr;
    QSpinBox* spin_height_ = nullptr;
    QSpinBox* spin_dpi_ = nullptr;
    QComboBox* combo_depth_ = nullptr;
    QComboBox* combo_page_ = nullptr;
    QSpinBox* spin_margin_ = nullptr;
    QCheckBox* check_transparent_ = nullptr;
    QRadioButton* radio_whole_ = nullptr;
    QRadioButton* radio_layers_ = nullptr;
    QComboBox* combo_scope_ = nullptr;
    QLineEdit* edit_name_ = nullptr;
    QLineEdit* edit_folder_ = nullptr;
    QLabel* label_files_ = nullptr;
    QLabel* label_result_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QPushButton* btn_open_folder_ = nullptr;
    QPushButton* btn_export_ = nullptr;
    QPushButton* btn_close_ = nullptr;
    QTimer progress_timer_;
    std::shared_ptr<ExportControl> control_;   // nulo = parado
    bool has_exported_ = false;
};

} // namespace Draw
