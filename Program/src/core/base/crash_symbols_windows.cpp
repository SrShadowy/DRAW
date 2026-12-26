#include "crash_symbols_windows.hpp"

#include <algorithm>
#include <cstddef>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#if defined(__GNUC__)
#include <cxxabi.h>
#endif

namespace Draw::CrashReport {

namespace {

constexpr size_t kNameBytes = 1024;
constexpr WORD kFunctionType = 0x20;         // "função" no tipo do símbolo COFF
constexpr DWORD kStringTableSizeBytes = 4;   // a tabela de nomes começa pelo próprio tamanho
char name_buffer[kNameBytes];

// O arquivo do módulo mapeado só para leitura: não usa a memória do programa.
class MappedModule {
public:
    explicit MappedModule(const wchar_t* path) noexcept {
        file_ = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER size{};
        if (file_ == INVALID_HANDLE_VALUE || !GetFileSizeEx(file_, &size)) {
            return;
        }
        mapping_ = CreateFileMappingW(file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (mapping_ != nullptr) {
            data_ = static_cast<const uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
            size_ = data_ != nullptr ? static_cast<uint64_t>(size.QuadPart) : 0;
        }
    }
    ~MappedModule() {
        if (data_ != nullptr) {
            UnmapViewOfFile(data_);
        }
        if (mapping_ != nullptr) {
            CloseHandle(mapping_);
        }
        if (file_ != INVALID_HANDLE_VALUE) {
            CloseHandle(file_);
        }
    }
    MappedModule(const MappedModule&) = delete;
    MappedModule& operator=(const MappedModule&) = delete;

    // `count` itens a partir de `offset`, ou nulo se passar do fim do arquivo.
    template <typename T>
    [[nodiscard]] const T* At(uint64_t offset, uint64_t count = 1) const noexcept {
        const bool fits = offset <= size_ && count <= (size_ - offset) / sizeof(T);
        return fits ? reinterpret_cast<const T*>(data_ + offset) : nullptr;
    }
    [[nodiscard]] uint64_t Size() const noexcept { return size_; }

private:
    HANDLE file_ = INVALID_HANDLE_VALUE;
    HANDLE mapping_ = nullptr;
    const uint8_t* data_ = nullptr;
    uint64_t size_ = 0;
};

// O nome cabe em 8 bytes no próprio símbolo ou fica na tabela de nomes, logo depois dos símbolos.
void CopyName(const MappedModule& module, const IMAGE_SYMBOL& symbol, uint64_t strings) noexcept {
    const char* from = reinterpret_cast<const char*>(symbol.N.ShortName);
    uint64_t limit = IMAGE_SIZEOF_SHORT_NAME;
    if (symbol.N.Name.Short == 0) {
        const uint64_t at = strings + symbol.N.Name.Long;
        from = symbol.N.Name.Long >= kStringTableSizeBytes ? module.At<char>(at) : nullptr;
        limit = from != nullptr ? module.Size() - at : 0;
    }
    size_t length = 0;
    while (length < std::min<uint64_t>(limit, kNameBytes - 1) && from[length] != '\0') {
        name_buffer[length] = from[length];
        ++length;
    }
    name_buffer[length] = '\0';
}

// "_ZN4Draw3FooEv" -> "Draw::Foo()". Pede memória: por isso a pilha sem nomes já foi gravada antes.
const char* Readable(const char* name) noexcept {
#if defined(__GNUC__)
    int status = 0;
    if (const char* text = abi::__cxa_demangle(name, nullptr, nullptr, &status)) {
        return text;   // o processo está acabando: não há por que devolver
    }
#endif
    return name;
}

} // namespace

FunctionName FindFunction(const wchar_t* module_path, uint32_t rva) noexcept {
    const MappedModule module(module_path);
    const auto* dos = module.At<IMAGE_DOS_HEADER>(0);
    if (dos == nullptr || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0) {
        return {};
    }
    const uint64_t header_at = static_cast<uint64_t>(dos->e_lfanew) + sizeof(DWORD);   // depois de "PE\0\0"
    const auto* header = module.At<IMAGE_FILE_HEADER>(header_at);
    if (header == nullptr || header->PointerToSymbolTable == 0) {
        return {};
    }
    const uint64_t sections_at = header_at + sizeof(IMAGE_FILE_HEADER) + header->SizeOfOptionalHeader;
    const auto* sections = module.At<IMAGE_SECTION_HEADER>(sections_at, header->NumberOfSections);
    const uint64_t symbols_at = header->PointerToSymbolTable;
    const uint64_t count = header->NumberOfSymbols;
    const auto* symbols = module.At<IMAGE_SYMBOL>(symbols_at, count);
    if (sections == nullptr || symbols == nullptr) {
        return {};
    }

    const IMAGE_SYMBOL* best = nullptr;
    uint32_t best_rva = 0;
    for (uint64_t i = 0; i < count; i += uint64_t{1} + symbols[i].NumberOfAuxSymbols) {
        const IMAGE_SYMBOL& symbol = symbols[i];
        if (symbol.Type != kFunctionType || symbol.SectionNumber < 1 ||
            symbol.SectionNumber > header->NumberOfSections) {
            continue;
        }
        const IMAGE_SECTION_HEADER& section = sections[symbol.SectionNumber - 1];
        const uint32_t start = section.VirtualAddress + symbol.Value;
        const bool same_section = rva >= section.VirtualAddress &&
                                  rva - section.VirtualAddress < section.Misc.VirtualSize;
        if (same_section && start <= rva && (best == nullptr || start > best_rva)) {
            best = &symbol;
            best_rva = start;
        }
    }
    if (best == nullptr) {
        return {};
    }
    CopyName(module, *best, symbols_at + count * sizeof(IMAGE_SYMBOL));
    return {Readable(name_buffer), rva - best_rva};
}

} // namespace Draw::CrashReport
