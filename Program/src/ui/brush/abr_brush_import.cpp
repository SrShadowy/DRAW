#include "abr_brush_import.hpp"
#include "../../io/abr_reader.hpp"

namespace Draw {

BrushImportReport BuildAbrPresets(const QString& abr_path, const QString& tips_dir) {
    BrushImportReport report;
    const AbrReadResult read = ReadAbrFile(abr_path.toStdString());
    report.error = QString::fromStdString(read.error);
    report.skipped_computed = read.skipped_computed;
    report.skipped_invalid = read.skipped_invalid;
    if (!read.ok) {
        return report;
    }
    std::vector<ImportedTip> tips;
    for (const AbrTip& abr : read.tips) {
        ImportedTip tip;
        tip.name = abr.name;
        tip.image = CoverageToGrayImage(abr.width, abr.height, abr.mask.data());
        if (abr.spacing_percent != kAbrNoSpacing) {
            tip.spacing = static_cast<double>(abr.spacing_percent) / kPercentScale;
        }
        tips.push_back(std::move(tip));
    }
    AppendTipPresets(tips, abr_path, tips_dir, report);
    return report;
}

} // namespace Draw
