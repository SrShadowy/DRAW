#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <optional>
#include <vector>

namespace Draw {

inline constexpr char kCoopServersFileName[] = "coop_servers.json";
inline constexpr int kCoopServersVersion = 1;
inline constexpr size_t kMaxCoopServers = 50;
inline constexpr int kMaxCoopServerNameLength = 40;
inline constexpr qint64 kMaxCoopServersFileBytes = 64 * 1024;

struct CoopServerEntry {
    QString name;
    QUrl url;
    friend bool operator==(const CoopServerEntry&, const CoopServerEntry&) = default;
};

// Os servidores de salas que a pessoa guardou, num JSON ao lado do settings.bin. O padrão do DRAW não
// entra aqui, e qual está em uso continua no settings.bin.
class CoopServerList {
public:
    enum class LoadState { Loaded, Missing, Damaged };
    enum class AddState { Added, Repeated, Full };
    struct ImportCount {
        int added = 0;
        int repeated = 0;
        int invalid = 0;
        int no_room = 0;   // a lista encheu
    };

    [[nodiscard]] static QString DefaultPath();
    // nullopt = não é uma lista. Entrada inválida ou repetida fica de fora, e só valem as primeiras
    // kMaxCoopServers.
    [[nodiscard]] static std::optional<std::vector<CoopServerEntry>> Parse(const QByteArray& json,
                                                                           ImportCount* count = nullptr);
    [[nodiscard]] static QByteArray Serialize(const std::vector<CoopServerEntry>& entries);
    // Uma linha só, sem caracteres invisíveis, no tamanho máximo.
    [[nodiscard]] static QString CleanName(const QString& name);

    // Arquivo estragado: guarda uma cópia (BackupPath) e fica com a lista vazia.
    LoadState Load(const QString& path);
    // false = não gravou. Nunca grava por cima de um arquivo estragado que não deu para copiar.
    bool Save() const;
    [[nodiscard]] QString BackupPath() const;

    [[nodiscard]] const std::vector<CoopServerEntry>& Entries() const noexcept { return entries_; }
    void SetEntries(std::vector<CoopServerEntry> entries) { entries_ = std::move(entries); }
    [[nodiscard]] const CoopServerEntry* Find(const QUrl& url) const;
    // Sem nome, vale o endereço.
    AddState Add(const QString& name, const QUrl& url);
    void Remove(const QUrl& url);
    // O servidor em uso que não está na lista (escolhido numa versão antiga) entra nela.
    // true = entrou. Vale mesmo com a lista cheia: aí aparece, mas o arquivo guarda os outros.
    bool KeepInUse(const QUrl& url);
    // nullopt = não é uma lista de servidores.
    std::optional<ImportCount> Import(const QByteArray& json);

    // "DRAW (padrão)", o nome na lista ou o endereço.
    [[nodiscard]] QString NameOf(const QUrl& url) const;

private:
    QString path_;
    bool may_save_ = true;
    std::vector<CoopServerEntry> entries_;
};

} // namespace Draw
