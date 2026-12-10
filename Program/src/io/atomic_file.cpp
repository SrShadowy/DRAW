#include "atomic_file.hpp"
#include <system_error>
#include <utility>

#if defined(_WIN32)
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <fcntl.h>
#endif

namespace Draw {

namespace {

void SyncPathToDisk(const std::string& path) noexcept {
#if defined(_WIN32)
    int fd = _open(path.c_str(), _O_RDONLY | _O_BINARY);
    if (fd >= 0) {
        _commit(fd);
        _close(fd);
    }
#else
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
#endif
}

} // namespace

AtomicFileWriter::AtomicFileWriter(std::string target_path)
    : target_path_(std::move(target_path)) {
    if (target_path_.empty()) {
        return;
    }

    temp_path_ = target_path_ + ".tmp";

    std::error_code ec;
    // Limpa qualquer arquivo temporário órfão de tentativas anteriores
    if (std::filesystem::exists(temp_path_, ec)) {
        std::filesystem::remove(temp_path_, ec);
    }

    // Abre o arquivo temporário no mesmo diretório em modo binário truncado
    stream_.open(temp_path_, std::ios::binary | std::ios::trunc);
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
    SyncPathToDisk(temp_path_);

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
        // Fallback em caso de falha de rename direto
        std::filesystem::copy_file(temp_path_, target_path_, 
                                   std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::remove(temp_path_, ec);
        if (ec) {
            return Status::IOError;
        }
    }

    // 5. Sincroniza o arquivo final após a renomeação
    SyncPathToDisk(target_path_);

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
