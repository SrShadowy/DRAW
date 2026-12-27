#include "atomic_file.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <system_error>
#include <utility>

#include <cerrno>
#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif

namespace Draw {

namespace {

constexpr int kTempPathAttempts = 8;
constexpr size_t kTempSuffixLength = 16;
constexpr auto kTempFileMaxAge = std::chrono::hours(24);

std::string RandomSuffix() {
    std::random_device random;
    char suffix[kTempSuffixLength + 1];
    std::snprintf(suffix, sizeof(suffix), "%08x%08x",
                  static_cast<unsigned>(random()), static_cast<unsigned>(random()));
    return suffix;
}

bool IsOwnTempName(const std::string& name, const std::string& prefix) {
    constexpr const char* kTmpSuffix = ".tmp";
    const std::string suffix = kTmpSuffix;
    if (name.size() != prefix.size() + kTempSuffixLength + suffix.size() ||
        name.compare(0, prefix.size(), prefix) != 0 ||
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return false;
    }
    for (size_t i = prefix.size(); i < prefix.size() + kTempSuffixLength; ++i) {
        const char ch = name[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) {
            return false;
        }
    }
    return true;
}

// Apaga sobras antigas do mesmo destino; falha de varredura nunca impede o salvamento.
void RemoveStaleTempFiles(const std::string& target_path) noexcept {
    try {
        const std::filesystem::path target(target_path);
        std::filesystem::path dir = target.parent_path();
        if (dir.empty()) {
            dir = ".";
        }
        const std::string prefix = target.filename().string() + ".";
        const auto now = std::filesystem::file_time_type::clock::now();

        std::error_code ec;
        std::filesystem::directory_iterator it(dir, ec);
        const std::filesystem::directory_iterator end;
        while (!ec && it != end) {
            // O nome primeiro: descarta quase todos sem perguntar nada ao disco.
            if (IsOwnTempName(it->path().filename().string(), prefix) &&
                it->symlink_status(ec).type() == std::filesystem::file_type::regular) {
                const auto write_time = it->last_write_time(ec);
                if (!ec && now - write_time > kTempFileMaxAge) {
                    std::filesystem::remove(it->path(), ec);
                }
            }
            ec.clear();
            it.increment(ec);
        }
    } catch (...) {
        // Nome de arquivo que o Windows não converte, falta de memória: fica a sobra, mas salva.
    }
}

// Nome imprevisível no mesmo diretório: um .tmp fixo pode ser adivinhado por outro processo.
std::string MakeTempPath(const std::string& target_path) {
    std::error_code ec;
    for (int attempt = 0; attempt < kTempPathAttempts; ++attempt) {
        const std::string candidate = target_path + "." + RandomSuffix() + ".tmp";
        if (!std::filesystem::exists(candidate, ec)) {
            return candidate;
        }
    }
    return {};
}

// false = o disco recusou os dados (cheio, cota, defeito). Sistema de arquivos sem fsync não conta.
bool SyncPathToDisk(const std::string& path) noexcept {
#if defined(_WIN32)
    int fd = _open(path.c_str(), _O_RDWR | _O_BINARY);   // _commit falha num arquivo aberto só para ler
    if (fd < 0) {
        return true;
    }
    const bool refused = _commit(fd) != 0 && (errno == EIO || errno == ENOSPC);
    _close(fd);
#else
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        return true;
    }
    const bool refused = ::fsync(fd) != 0 && (errno == EIO || errno == ENOSPC || errno == EDQUOT);
    ::close(fd);
#endif
    return !refused;
}

} // namespace

AtomicFileWriter::AtomicFileWriter(std::string target_path)
    : target_path_(std::move(target_path)) {
    if (target_path_.empty()) {
        return;
    }

    RemoveStaleTempFiles(target_path_);
    temp_path_ = MakeTempPath(target_path_);

    // Abre o arquivo temporário no mesmo diretório em modo binário truncado
    if (!temp_path_.empty()) {
        stream_.open(temp_path_, std::ios::binary | std::ios::trunc);
    }
}

AtomicFileWriter::~AtomicFileWriter() {
    Abort();
}

AtomicFileWriter::AtomicFileWriter(AtomicFileWriter&& other) noexcept
    : target_path_(std::move(other.target_path_)),
      temp_path_(std::move(other.temp_path_)),
      stream_(std::move(other.stream_)),
      committed_(other.committed_) {
    other.committed_ = true; // Impede que o destruidor de 'other' descarte o arquivo
}

AtomicFileWriter& AtomicFileWriter::operator=(AtomicFileWriter&& other) noexcept {
    if (this != &other) {
        Abort();
        target_path_ = std::move(other.target_path_);
        temp_path_ = std::move(other.temp_path_);
        stream_ = std::move(other.stream_);
        committed_ = other.committed_;
        other.committed_ = true;
    }
    return *this;
}

bool AtomicFileWriter::IsOpen() const noexcept {
    return stream_.is_open() && stream_.good();
}

Status AtomicFileWriter::Commit() {
    if (committed_) {
        return Status::Success;
    }

    if (!stream_.is_open() || !stream_.good()) {
        Abort();
        return Status::IOError;
    }

    // 1. Descarrega os buffers da aplicação para o kernel do SO
    stream_.flush();
    if (!stream_.good()) {
        Abort();
        return Status::IOError;
    }

    stream_.close();

    // 2. Garante persistência física no disco físico (fsync)
    if (stream_.fail() || !SyncPathToDisk(temp_path_)) {
        Abort();
        return Status::IOError;
    }

    std::error_code ec;

    // 3. Backup de uma geração (.bak) da versão imediatamente anterior
    if (std::filesystem::exists(target_path_, ec)) {
        std::string bak_path = target_path_ + ".bak";
        if (std::filesystem::exists(bak_path, ec)) {
            std::filesystem::remove(bak_path, ec);
        }
        std::filesystem::copy_file(target_path_, bak_path, 
                                   std::filesystem::copy_options::overwrite_existing, ec);
    }

    // 4. Substituição atômica no sistema de arquivos
    std::filesystem::rename(temp_path_, target_path_, ec);
    if (ec) {
        // Windows: arquivo aberto por outro programa pode recusar a troca e ainda aceitar a cópia.
        std::filesystem::copy_file(temp_path_, target_path_, 
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            Abort();
            return Status::IOError;
        }
        std::filesystem::remove(temp_path_, ec);   // sobra não desfaz o salvamento
    }

    // 5. Sincroniza o arquivo final após a renomeação
    if (!SyncPathToDisk(target_path_)) {
        committed_ = true;   // o temporário já não existe
        return Status::IOError;
    }

    committed_ = true;
    return Status::Success;
}

void AtomicFileWriter::Abort() noexcept {
    if (committed_) {
        return;
    }

    if (stream_.is_open()) {
        stream_.close();
    }

    if (!temp_path_.empty()) {
        std::error_code ec;
        std::filesystem::remove(temp_path_, ec);
    }
}

} // namespace Draw
