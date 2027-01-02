#include "pdf_page.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kPointsPerInch = 72;
constexpr double kTenthsOfMmPerInch = 254;
constexpr double kTenthsPerMm = 10;
constexpr double kDefaultPdfDpi = 300;
// Maior lado de página que os leitores aceitam, em unidades (14400 = 200 polegadas).
constexpr double kMaxPageUnits = 14400;

// Folha em pé, em décimos de milímetro.
struct Sheet {
    double width = 0;
    double height = 0;
};

Sheet SheetOf(PdfPageSize page) noexcept {
    switch (page) {
    case PdfPageSize::A5: return {1480, 2100};
    case PdfPageSize::A3: return {2970, 4200};
    case PdfPageSize::Letter: return {2159, 2794};
    case PdfPageSize::A4:
    case PdfPageSize::Drawing: break;
    }
    return {2100, 2970};
}

double TenthsToPoints(double tenths) noexcept {
    return tenths / kTenthsOfMmPerInch * kPointsPerInch;
}

} // namespace

PdfPageLayout PlacePdfImage(PdfPageSize page, int margin_mm, int32_t width_px, int32_t height_px,
                            double dpi) noexcept {
    PdfPageLayout out;
    const double image_w = std::max(1, width_px);
    const double image_h = std::max(1, height_px);
    const double margin = TenthsToPoints(std::clamp(margin_mm, 0, kMaxPdfMarginMm) * kTenthsPerMm);
    if (page == PdfPageSize::Drawing) {
        const double points_per_px = kPointsPerInch / (dpi > 0 && std::isfinite(dpi) ? dpi : kDefaultPdfDpi);
        out.width = image_w * points_per_px;
        out.height = image_h * points_per_px;
        out.page_width = out.width + margin * 2;
        out.page_height = out.height + margin * 2;
    } else {
        Sheet sheet = SheetOf(page);
        if (image_w > image_h) {
            std::swap(sheet.width, sheet.height);
        }
        out.page_width = TenthsToPoints(sheet.width);
        out.page_height = TenthsToPoints(sheet.height);
        const double fit = std::min((out.page_width - margin * 2) / image_w, (out.page_height - margin * 2) / image_h);
        out.width = image_w * fit;
        out.height = image_h * fit;
    }
    out.user_unit = std::max(1, static_cast<int>(std::ceil(std::max(out.page_width, out.page_height) / kMaxPageUnits)));
    for (double* value : {&out.page_width, &out.page_height, &out.width, &out.height}) {
        *value /= out.user_unit;
    }
    out.x = (out.page_width - out.width) / 2;
    out.y = (out.page_height - out.height) / 2;
    return out;
}

} // namespace Draw
