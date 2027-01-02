#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace Draw {

// Um canal de 16 bits do PSD comprimido em zip com previsão (cada amostra vira a diferença da anterior na
// linha), como o Photoshop grava. Recebe amostras de 8 bits: 0..255 vira 0..65535 exato (v * 257).
class PsdZipChannel {
public:
    PsdZipChannel();
    ~PsdZipChannel();
    PsdZipChannel(const PsdZipChannel&) = delete;
    PsdZipChannel& operator=(const PsdZipChannel&) = delete;

    void AddRow(const uint8_t* row, size_t count);
    // Depois da última linha. false = o zlib falhou em algum ponto.
    [[nodiscard]] bool Finish();
    [[nodiscard]] const std::vector<uint8_t>& Data() const noexcept { return data_; }

private:
    void Run(const uint8_t* bytes, size_t size, int flush);

    struct Stream;
    std::unique_ptr<Stream> stream_;
    std::vector<uint8_t> row_bytes_;
    std::vector<uint8_t> data_;
    bool ok_ = false;
};

} // namespace Draw
