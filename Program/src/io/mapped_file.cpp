#include "mapped_file.hpp"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace Draw {

MappedFile::~MappedFile() {
    Close();
}

#if defined(_WIN32)

bool MappedFile::Open(const std::string& path) {
    Close();
    // Caminho estreito (página de código ANSI), igual ao std::ifstream que os outros leitores usam.
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    file_ = file;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0) {
        Close();
        return false;
    }
    if (size.QuadPart == 0) {
        return true;
    }
    mapping_ = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_) {
        Close();
        return false;
    }
    data_ = static_cast<const uint8_t*>(MapViewOfFile(static_cast<HANDLE>(mapping_), FILE_MAP_READ, 0, 0, 0));
    if (!data_) {
        Close();
        return false;
    }
    size_ = static_cast<std::size_t>(size.QuadPart);
    return true;
}

void MappedFile::Close() noexcept {
    if (data_) {
        UnmapViewOfFile(data_);
    }
    if (mapping_) {
        CloseHandle(static_cast<HANDLE>(mapping_));
    }
    if (file_) {
        CloseHandle(static_cast<HANDLE>(file_));
    }
    data_ = nullptr;
    size_ = 0;
    mapping_ = nullptr;
    file_ = nullptr;
}

#else

bool MappedFile::Open(const std::string& path) {
    Close();
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    if (st.st_size == 0) {
        ::close(fd);
        return true;
    }
    const std::size_t size = static_cast<std::size_t>(st.st_size);
    void* addr = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);   // o mapeamento continua valendo sem o descritor
    if (addr == MAP_FAILED) {
        return false;
    }
    // Leitura quase toda em sequência: pede ao sistema para adiantar as páginas.
    ::madvise(addr, size, MADV_SEQUENTIAL);
    data_ = static_cast<const uint8_t*>(addr);
    size_ = size;
    return true;
}

void MappedFile::Close() noexcept {
    if (data_) {
        ::munmap(const_cast<uint8_t*>(data_), size_);
    }
    data_ = nullptr;
    size_ = 0;
}

#endif

} // namespace Draw
