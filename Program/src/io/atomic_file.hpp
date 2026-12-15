#pragma once

#include "../core/base/types.hpp"
#include <string>
#include <fstream>
#include <filesystem>

namespace Draw {

/// Gerenciador de Escrita Atômica e Resiliente de Arquivos (RAII)
/// Garante que:
/// 1. A gravação ocorre em um arquivo temporário (.tmp) no mesmo diretório.
/// 2. O arquivo é descarregado e sincronizado no disco (fsync) antes da substituição.
/// 3. Se o arquivo de destino já existir, cria backup (.bak) de uma geração.
/// 4. A substituição final é atômica (std::filesystem::rename).
/// 5. Falhas ou cancelamentos limpam o arquivo .tmp sem tocar no destino original.
class AtomicFileWriter {
public:
    explicit AtomicFileWriter(std::string target_path);
    ~AtomicFileWriter();

    // Impede cópia para preservar semântica RAII estrita
    AtomicFileWriter(const AtomicFileWriter&) = delete;
    AtomicFileWriter& operator=(const AtomicFileWriter&) = delete;

    // Permite movimentação
    AtomicFileWriter(AtomicFileWriter&&) noexcept;
    AtomicFileWriter& operator=(AtomicFileWriter&&) noexcept;

    /// Verifica se o arquivo temporário foi aberto com sucesso para escrita
    [[nodiscard]] bool IsOpen() const noexcept;

    /// Retorna o fluxo de saída para gravação dos dados
    [[nodiscard]] std::ofstream& Stream() noexcept { return stream_; }

    /// Conclui a gravação, sincroniza com o disco, gera backup (.bak) e renomeia atomicamente
    [[nodiscard]] Status Commit();

    /// Cancela a gravação e descarta o arquivo temporário
    void Abort() noexcept;

    /// Caminho do arquivo de destino final
    [[nodiscard]] const std::string& TargetPath() const noexcept { return target_path_; }

    /// Caminho do arquivo temporário atual
    [[nodiscard]] const std::string& TempPath() const noexcept { return temp_path_; }

private:
    std::string target_path_;
    std::string temp_path_;
    std::ofstream stream_;
    bool committed_ = false;
};

} // namespace Draw
