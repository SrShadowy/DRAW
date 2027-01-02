#include "export_job.hpp"
#include "atomic_file.hpp"
#include "image_exporter.hpp"
#include "image_scale.hpp"
#include "pdf_writer.hpp"
#include "psd_writer.hpp"

#include <algorithm>
#include <new>

namespace Draw {

namespace {

// A imagem de um arquivo ou de uma página, já no tamanho pedido. false = foi cancelado.
bool RenderForJob(const Canvas& canvas, const ExportJob& job, const LayerExportEntry* layer,
                  const ExportControl& control, RasterImageBuffer& image) {
    const bool with_paper = !(job.settings.transparent && FormatKeepsAlpha(job.settings.format));
    image = layer ? RenderLayerToRgba(canvas, layer->layer_id, with_paper)
                  : ImageExporter::RenderToRgba(canvas, with_paper);
    if (control.cancel) {
        return false;
    }
    if (job.width != image.width || job.height != image.height) {
        image = ScaleRgba(image, job.width, job.height);
    }
    image.dpi = job.dpi;
    return !control.cancel;
}

// Um arquivo de imagem. false = falhou ou foi cancelado antes de gravar.
bool WriteImage(const Canvas& canvas, const ExportJob& job, const LayerExportEntry* layer, const std::string& path,
                const ExportControl& control) {
    RasterImageBuffer image;
    if (!RenderForJob(canvas, job, layer, control, image)) {
        return false;
    }
    const bool lossy = job.settings.format == ExportFormat::Jpeg;
    return EncodeRasterImageFile(path, image, lossy ? job.settings.jpeg_quality : -1);
}

// O PDF inteiro: uma página com a imagem, ou uma por camada. Uma página que falha derruba o arquivo.
bool WritePdf(const Canvas& canvas, const ExportJob& job, const std::string& path, ExportControl& control) {
    AtomicFileWriter file(path);
    if (!file.IsOpen()) {
        return false;
    }
    PdfWriter pdf(file.Stream());
    const PdfPageLayout page = PlacePdfImage(job.settings.pdf_page, job.settings.pdf_margin_mm, job.width, job.height,
                                             job.dpi);
    const int pages = ExportJobSteps(job);
    for (int i = 0; i < pages; ++i) {
        RasterImageBuffer image;
        const LayerExportEntry* layer = job.settings.per_layer ? &job.layers[static_cast<size_t>(i)] : nullptr;
        if (!RenderForJob(canvas, job, layer, control, image) || !pdf.AddImagePage(image, page, &control.cancel)) {
            file.Abort();
            return false;
        }
        control.done = i + 1;
    }
    if (!pdf.Finish(job.name)) {
        file.Abort();
        return false;
    }
    return IsOk(file.Commit());
}

bool WriteJobFile(const Canvas& canvas, const ExportJob& job, size_t index, const std::string& path,
                  ExportControl& control) {
    const bool size_ok = job.width > 0 && job.height > 0 && job.width <= kMaxExportSidePx &&
                         job.height <= kMaxExportSidePx;
    if (FormatKeepsLayers(job.settings.format)) {
        PsdWriteOptions options;
        options.variant = job.settings.format == ExportFormat::Psb ? PsdVariant::Psb : PsdVariant::Psd;
        options.sixteen_bits = job.settings.psd_sixteen_bits;
        return IsOk(PsdWriter::SaveToFile(path, canvas, options));
    }
    if (job.settings.format == ExportFormat::Pdf) {
        return size_ok && WritePdf(canvas, job, path, control);
    }
    return size_ok && WriteImage(canvas, job, job.settings.per_layer ? &job.layers[index] : nullptr, path, control);
}

} // namespace

std::vector<std::string> ExportJobPaths(const ExportJob& job) {
    const bool pages = job.settings.format == ExportFormat::Pdf;   // as camadas viram páginas de um arquivo só
    if (pages && job.settings.per_layer && job.layers.empty()) {
        return {};
    }
    if (job.settings.per_layer && !pages) {
        return LayerExportPaths(job.layers, job.folder, job.name, job.settings.format);
    }
    return LayerExportPaths({{0, SanitizeFileStem(job.name)}}, job.folder, "", job.settings.format);
}

int ExportJobSteps(const ExportJob& job) {
    return job.settings.per_layer ? static_cast<int>(job.layers.size()) : 1;
}

ExportOutcome RunExportJob(const Canvas& canvas, const ExportJob& job, ExportControl& control) {
    ExportOutcome outcome;
    const std::vector<std::string> paths = ExportJobPaths(job);
    for (size_t i = 0; i < paths.size() && !control.cancel; ++i) {
        bool ok = false;
        try {
            ok = WriteJobFile(canvas, job, i, paths[i], control);
        } catch (const std::bad_alloc&) {
            ok = false;   // sem memória para este arquivo: conta como falha e o programa segue
        }
        if (ok) {
            ++outcome.written;
        } else if (!control.cancel) {
            outcome.failed.push_back(paths[i]);
        }
        control.done = std::max(control.done.load(), static_cast<int>(i) + 1);
    }
    outcome.cancelled = control.cancel && outcome.written < static_cast<int>(paths.size());
    return outcome;
}

} // namespace Draw
