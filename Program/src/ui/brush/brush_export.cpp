#include "brush_export.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../io/brush_file.hpp"
#include "../../io/brush_pack.hpp"
#include "../common/ui_text.hpp"
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <vector>

namespace Draw {

namespace {

// Diálogo de "Salvar como" com a extensão garantida; vazio = cancelado.
QString AskSavePath(QWidget* parent, const QString& title, const QString& suggested, const QString& filter,
                    const QString& suffix) {
    QString path = QFileDialog::getSaveFileName(parent, title, suggested, filter);
    if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty()) {
        path += "." + suffix;
    }
    return path;
}

} // namespace

void ExportBrushFileInteractive(QWidget* parent, const BrushPreset& preset) {
    const QString path = AskSavePath(parent, UiText::tr("Exportar Pincel"), QString::fromStdString(preset.name) + ".drawbrush",
                                     UiText::tr("Pincel DRAW (*.drawbrush)"), "drawbrush");
    if (path.isEmpty()) {
        return;
    }
    if (!SaveBrushFile(path.toStdString(), preset)) {
        QMessageBox::warning(parent, UiText::tr("Exportar Pincel"), UiText::tr("Não foi possível gravar o arquivo .drawbrush."));
    }
}

void ExportCustomBrushPackInteractive(QWidget* parent, const std::vector<GradientPreset>& gradients) {
    std::vector<BrushPreset> custom;
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        if (!preset.is_builtin) {
            custom.push_back(preset);
        }
    }
    if (custom.empty()) {
        QMessageBox::information(parent, UiText::tr("Exportar Pincéis"), UiText::tr("Não há pincéis personalizados para exportar."));
        return;
    }
    if (custom.size() > kBrushPackMaxBrushes) {
        QMessageBox::warning(parent, UiText::tr("Exportar Pincéis"),
                             UiText::tr("O pacote aceita até %1 pincéis.").arg(kBrushPackMaxBrushes));
        return;
    }
    const QString path = AskSavePath(parent, UiText::tr("Exportar Pincéis"), UiText::tr("Meus Pincéis.drawbrushes"),
                                     UiText::tr("Pacote de Pincéis DRAW (*.drawbrushes)"), "drawbrushes");
    if (path.isEmpty()) {
        return;
    }
    if (!SaveBrushPack(path.toStdString(), custom, gradients)) {
        QMessageBox::warning(parent, UiText::tr("Exportar Pincéis"), UiText::tr("Não foi possível gravar o arquivo .drawbrushes."));
        return;
    }
    QString summary = UiText::tr("%1 pincel(is) exportado(s).").arg(custom.size());
    if (!gradients.empty()) {
        summary += UiText::tr("\n%1 degradê(s) no mesmo arquivo.").arg(gradients.size());
    }
    QMessageBox::information(parent, UiText::tr("Exportar Pincéis"), summary);
}

} // namespace Draw
