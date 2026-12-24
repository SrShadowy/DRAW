#include "export_job.hpp"
#include "image_exporter.hpp"
#include "image_scale.hpp"
#include "psd_writer.hpp"

#include <new>

namespace Draw {

namespace {

// Um arquivo de imagem. false = falhou ou foi cancelado antes de gravar.
bool WriteImage(const Canvas& canvas, const ExportJob& job, const LayerExportEntry* layer, const std::string& path,
                const ExportControl& control) {
    const bool with_paper = !(job.settings.transparent && FormatKeepsAlpha(job.settings.format));
    RasterImageBuffer image = layer ? RenderLayerToRgba(canvas, layer->layer_id, with_paper)
                                    : ImageExporter::RenderToRgba(canvas, with_paper);
    if (control.cancel) {
        return false;
    }
    if (job.width != image.width || job.height != image.height) {
        image = ScaleRgba(image, job.width, job.height);
    }
    if (control.cancel) {
        return false;
    }
    image.dpi = job.dpi;
    const bool lossy = job.settings.format == ExportFormat::Jpeg;
    return EncodeRasterImageFile(path, image, lossy ? job.settings.jpeg_quality : -1);
}

} // namespace

std::vector<std::string> ExportJobPaths(const ExportJob& job) {
    if (job.settings.per_layer) {
        return LayerExportPaths(job.layers, job.folder, job.name, job.settings.format);
    }
    return LayerExportPaths({{0, SanitizeFileStem(job.name)}}, job.folder, "", job.settings.format);
}

ExportOutcome RunExportJob(const Canvas& canvas, const ExportJob& job, ExportControl& control) {
    ExportOutcome outcome;
    const std::vector<std::string> paths = ExportJobPaths(job);
    const bool size_ok = job.width > 0 && job.height > 0 && job.width <= kMaxExportSidePx &&
                         job.height <= kMaxExportSidePx;
    for (size_t i = 0; i < paths.size() && !control.cancel; ++i) {
        bool ok = false;
        try {
            if (job.settings.format == ExportFormat::Psd) {
                ok = IsOk(PsdWriter::SaveToFile(paths[i], canvas));
            } else {
                ok = size_ok && WriteImage(canvas, job, job.settings.per_layer ? &job.layers[i] : nullptr, paths[i],
                                           control);
            }
        } catch (const std::bad_alloc&) {
            ok = false;   // sem memória para este arquivo: conta como falha e o programa segue
        }
        if (ok) {
            ++outcome.written;
        } else if (!control.cancel) {
            outcome.failed.push_back(paths[i]);
        }
        ++control.done;
    }
    outcome.cancelled = control.cancel && outcome.written < static_cast<int>(paths.size());
    return outcome;
}

} // namespace Draw
