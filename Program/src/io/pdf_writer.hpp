#pragma once

#include "pdf_page.hpp"
#include "raster_image_codec.hpp"
#include <atomic>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace Draw {

// Gravador de PDF com uma imagem por página (F42c), sem perda: RGB de 8 bits comprimido (Flate), linha a
// linha, direto no fluxo. Não guarda camadas nem transparência: o que não é opaco sai sobre branco.
// Uso: uma AddImagePage por página e Finish no fim. Qualquer false = o arquivo não presta.
class PdfWriter {
public:
    explicit PdfWriter(std::ostream& out);

    // `cancel` é olhado a cada linha (pode ser nulo); cancelar devolve false.
    [[nodiscard]] bool AddImagePage(const RasterImageBuffer& image, const PdfPageLayout& layout,
                                    const std::atomic<bool>* cancel = nullptr);
    // `title` em UTF-8; aparece na barra do leitor.
    [[nodiscard]] bool Finish(const std::string& title);

private:
    [[nodiscard]] int NewObject();       // número do próximo objeto, ainda sem lugar no arquivo
    void BeginObject(int number);
    void EndObject();
    void Text(std::string_view text);
    [[nodiscard]] bool WritePixels(const RasterImageBuffer& image, const std::atomic<bool>* cancel, uint64_t& bytes);

    std::ostream& out_;
    std::vector<uint64_t> offsets_;      // de cada objeto, na ordem dos números (o primeiro é o 1)
    std::vector<int> pages_;
};

} // namespace Draw
