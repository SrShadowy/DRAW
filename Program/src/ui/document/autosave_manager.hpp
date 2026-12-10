#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <string>
#include <memory>

namespace Draw {

class Canvas;

/// Informações de um documento para recuperação de sessão
struct RecoveryDocument {
    QString original_path;
    QString title;
    QString autosave_path;
    int64_t timestamp = 0;
};

/// Gerenciador de Autosave Periódico e Diário de Sessão
class AutosaveManager : public QObject {
    Q_OBJECT
public:
    explicit AutosaveManager(QObject* parent = nullptr);
    ~AutosaveManager() override;

    /// Inicia o timer de autosave periódico (padrão: 180 segundos)
    void Start(int interval_ms = 180000);

    /// Interrompe o timer de autosave
    void Stop();

    /// Agenda snapshot atomico de um documento modificado. ASSINCRONO: faz apenas a copia
    /// profunda do Canvas na thread da UI e entrega compressao/escrita ao QThreadPool.
    /// Retorna true se o trabalho foi escalonado; o resultado chega em SnapshotSaveFinished.
    bool SaveSnapshot(int doc_index, const QString& title, const QString& original_path, const Canvas& canvas);

    [[nodiscard]] int PendingSnapshots() const noexcept { return pending_snapshots_; }

    /// false = o snapshot agendado por último já tem este estado do documento: regravar seria repetir
    /// a cópia e a escrita do mesmo conteúdo (o timer continua batendo com o app parado).
    [[nodiscard]] bool HasChangedSinceSnapshot(int doc_index, const Canvas& canvas) const;

    /// Notifica que um documento foi salvo manualmente com sucesso (limpa snapshot)
    void OnDocumentSaved(int doc_index);

    /// Notifica que um documento foi fechado
    void OnDocumentClosed(int doc_index);

    /// Notifica encerramento limpo da aplicação (remove snapshots e diário)
    void OnCleanShutdown();

    /// Verifica se há sessão pendente de recuperação decorrente de crash ou encerramento abrupto
    [[nodiscard]] bool HasUnrecoveredSession() const;

    /// Retorna a lista de documentos recuperáveis da sessão anterior
    [[nodiscard]] std::vector<RecoveryDocument> GetRecoveryDocuments() const;

    /// Descarta todos os snapshots órfãos e limpa o diário de sessão
    void DiscardRecovery();

signals:
    /// Sinal emitido periodicamente solicitando salvamento aos controladores de documento
    void AutosaveTriggered();

    /// Emitido no inicio de cada SaveSnapshot (thread da UI, antes de escalonar o worker).
    /// Permite ao HUD/overlay observar que o salvamento esta em progresso.
    void SnapshotSaveStarted(int doc_index);

    /// Emitido na thread da UI quando UM worker termina (sucesso ou descarte por epoch).
    void SnapshotSaveFinished(int doc_index, bool success);

    /// Emitido quando pending_snapshots_ chega a zero: a UI pode esconder o overlay.
    void AllSnapshotsFinished();

private slots:
    void OnTimerTick();

private:
    // Sempre na thread da UI: atualiza journal, contador e emite os sinais de fim.
    void FinishSnapshot(int doc_index, bool success, const QString& title,
                        const QString& original_path, const QString& snapshot_path,
                        uint64_t epoch);
    void EnsureDirectoryExists();
    void WriteSessionJournal(const std::vector<RecoveryDocument>& docs, bool active);
    [[nodiscard]] std::vector<RecoveryDocument> ReadSessionJournal() const;
    [[nodiscard]] QString GetAutosaveDir() const;
    [[nodiscard]] QString GetJournalPath() const;

    QTimer* timer_ = nullptr;
    std::vector<RecoveryDocument> active_snapshots_;
    // Acessado SOMENTE na thread da UI; o worker carrega o valor por copia no lambda.
    std::unordered_map<int, uint64_t> doc_epoch_;
    // Um save por documento por vez: AtomicFileWriter usa <path>.tmp, entao dois jobs do MESMO
    // doc_index colidiriam no arquivo temporario. O tick seguinte pega o estado mais recente.
    std::unordered_set<int> docs_in_flight_;
    // Estado do documento no último snapshot agendado (CanvasChangeStamp). Sai daqui se o worker
    // falhar ou se o snapshot for removido, para o próximo tique gravar de novo.
    struct SnapshotStamp {
        const Canvas* canvas = nullptr;
        uint64_t stamp = 0;
    };
    std::unordered_map<int, SnapshotStamp> snapshot_stamps_;
    int pending_snapshots_ = 0;
};

} // namespace Draw
