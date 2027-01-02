#include "save_format_warnings.hpp"
#include "../../io/psd_writer.hpp"
#include "../../io/sai2_writer.hpp"
#include "../common/ui_text.hpp"
#include <QMessageBox>

namespace Draw {

namespace {

bool ConfirmSai2Compatibility(QWidget* parent, const Canvas& canvas) {
    auto report = Sai2Writer::CheckCompatibility(canvas);
    if (!report.is_fully_representable) {
        QString msg = UiText::tr("O formato Paint Tool SAI 2 (.sai2) possui limitações e não preserva os seguintes recursos deste documento:\n\n");
        for (const auto& w : report.warnings) {
            msg += "• " + QString::fromStdString(w) + "\n";
        }
        msg += UiText::tr("\nSalvar em .sai2 resultará em perda permanente dessas propriedades.\n"
               "Recomendamos salvar uma cópia no formato nativo (.draw).\n\n"
               "Deseja continuar e salvar em .sai2 mesmo assim?");
        auto res = QMessageBox::warning(parent, UiText::tr("Aviso de Compatibilidade com SAI 2"), msg,
                                        QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel);
        return (res == QMessageBox::Save);
    }
    return true;
}

// O PSD não guarda tudo do DRAW: avisa o que se perde (e recusa canvas grande demais).
bool ConfirmPsdCompatibility(QWidget* parent, const Canvas& canvas, PsdVariant variant) {
    const PsdCompatibilityReport report = PsdWriter::CheckCompatibility(canvas, variant);
    if (report.is_fully_representable) {
        return true;
    }
    QString msg = UiText::tr("O arquivo do Photoshop não guarda tudo deste documento:\n\n");
    for (const auto& w : report.warnings) {
        msg += "• " + QString::fromStdString(w) + "\n";
    }
    if (report.too_large) {
        QMessageBox::critical(parent, UiText::tr("Não dá para salvar em PSD"), msg);
        return false;
    }
    msg += UiText::tr("\nPara não perder nada, salve também uma cópia em .draw.\n\nSalvar mesmo assim?");
    const auto res = QMessageBox::warning(parent, UiText::tr("Aviso de compatibilidade com PSD"), msg,
                                          QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel);
    return res == QMessageBox::Save;
}

} // namespace

// Avisos do formato escolhido antes de gravar (.sai2, .psd e .psb perdem recursos).
bool ConfirmFormatCompatibility(QWidget* parent, const QString& path, const Canvas& canvas) {
    if (path.endsWith(".sai2", Qt::CaseInsensitive)) {
        return ConfirmSai2Compatibility(parent, canvas);
    }
    if (path.endsWith(".psd", Qt::CaseInsensitive)) {
        return ConfirmPsdCompatibility(parent, canvas, PsdVariant::Psd);
    }
    if (path.endsWith(".psb", Qt::CaseInsensitive)) {
        return ConfirmPsdCompatibility(parent, canvas, PsdVariant::Psb);
    }
    return true;
}

} // namespace Draw
