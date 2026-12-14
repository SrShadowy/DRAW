#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace Draw {

// Arquivo inteiro visto como memória só de leitura (mmap / MapViewOfFile), sem copiar para um
// vetor: o sistema traz as páginas sob demanda e pode devolvê-las quando falta RAM. Para ler
// arquivos grandes (PSD de vários GB) sem dobrar o uso de memória.
// Limite conhecido: se outro programa encurtar o arquivo enquanto ele está mapeado, ler a parte
// que sumiu derruba o processo no Linux (SIGBUS). No Windows o mapeamento impede a escrita.
class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    // false se não abriu ou não mapeou. Arquivo vazio abre com Size() == 0.
    [[nodiscard]] bool Open(const std::string& path);

    [[nodiscard]] const uint8_t* Data() const noexcept { return data_; }
    [[nodiscard]] std::size_t Size() const noexcept { return size_; }

private:
    void Close() noexcept;

    const uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
#if defined(_WIN32)
    void* file_ = nullptr;
    void* mapping_ = nullptr;
#endif
};

} // namespace Draw
