#include "autosave_manager.hpp"
#include "../../core/canvas/canvas_snapshot.hpp"
#include "../../io/draw_io.hpp"
#include "../../core/base/logger.hpp"
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>
#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>
#include <utility>

namespace Draw {

namespace {

// No Windows "C:/Users" e "c:/users" são a mesma pasta, e o Qt não uniformiza a caixa.
#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

// O diário é JSON no disco: só um caminho que resolve para dentro da pasta de autosave vale.
bool IsInsideAutosaveDir(const QString& autosave_dir, const QString& path) {
    if (path.isEmpty()) {
        return false;
    }
    const QString dir = QFileInfo(autosave_dir).canonicalFilePath();
    const QString file = QFileInfo(path).canonicalFilePath();
    return !dir.isEmpty() && !file.isEmpty() && file.startsWith(dir + QLatin1Char('/'), kPathCase);
}

QString AppDataDir() {
    const QString app_data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return app_data.isEmpty() ? QDir::homePath() + "/.local/share/DRAW" : app_data;
}

// O salvamento atômico guarda a versão anterior ao lado (.bak): sai junto.
void RemoveSnapshotFile(const QString& path) {
    QFile::remove(path);
    QFile::remove(path + ".bak");
}

std::vector<RecoveryDocument> ReadSessionJournal(const AutosaveSlot& slot) {
    std::vector<RecoveryDocument> list;
    QFile journal(slot.journal);
    if (!journal.open(QIODevice::ReadOnly)) {
        return list;
    }

    QJsonDocument doc = QJsonDocument::fromJson(journal.readAll());
    if (!doc.isObject()) {
        return list;
    }

    QJsonObject root = doc.object();
    if (!root["session_active"].toBool()) {
        return list;
    }

    QJsonArray arr = root["documents"].toArray();
    for (const auto& val : arr) {
        QJsonObject obj = val.toObject();
        QString path = obj["autosave_path"].toString();
        if (IsInsideAutosaveDir(slot.dir, path) && QFile::exists(path)) {
            RecoveryDocument r{};
            r.original_path = obj["original_path"].toString();
            r.title = obj["title"].toString();
            r.autosave_path = path;
            r.timestamp = obj["timestamp"].toInteger();
            list.push_back(r);
        }
    }
    return list;
}

} // namespace

AutosaveManager::AutosaveManager(QObject* parent)
    : QObject(parent), timer_(new QTimer(this)), slot_(TakeAutosaveSlot(AppDataDir())),
      abandoned_(TakeAbandonedSlots(AppDataDir())) {
    connect(timer_, &QTimer::timeout, this, &AutosaveManager::OnTimerTick);
}

AutosaveManager::~AutosaveManager() {
    Stop();
}

void AutosaveManager::Start(int interval_ms) {
    if (timer_) {
        timer_->start(interval_ms);
        LOG_INFO("IO", "Autosave ativado com intervalo de {}ms", interval_ms);
    }
}

void AutosaveManager::Stop() {
    if (timer_ && timer_->isActive()) {
        timer_->stop();
        LOG_INFO("IO", "Autosave pausado");
    }
}

void AutosaveManager::OnTimerTick() {
    emit AutosaveTriggered();
}

int AutosaveManager::NextDocumentKey() noexcept {
    static int next = 0;   // só a thread da UI abre documento
    return next++;
}

QString AutosaveManager::SnapshotPath(int doc_key) const {
    return slot_.dir + QString("/snapshot_%1.draw").arg(doc_key);
}

bool AutosaveManager::HasChangedSinceSnapshot(int doc_key, const Canvas& canvas) const {
    const auto it = snapshot_stamps_.find(doc_key);
    return it == snapshot_stamps_.end() || it->second.canvas != &canvas ||
           it->second.stamp != CanvasChangeStamp(canvas);
}

bool AutosaveManager::SaveSnapshot(int doc_key, const QString& title,
                                   const QString& original_path, const Canvas& canvas) {
    // Guarda ANTES do snapshot: um tick pulado nao deve pagar nada.
    if (docs_in_flight_.count(doc_key) != 0) {
        return false;   // worker anterior ainda grava o mesmo snapshot; este tick e ignorado
    }

    QDir().mkpath(slot_.dir);
    const QString snapshot_path = SnapshotPath(doc_key);

    // Snapshot NA THREAD DA UI, dividindo os ladrilhos com o documento (sem copiar pixel). O worker
    // so le o snapshot; o documento vivo pode continuar sendo desenhado, porque cada ladrilho que ele
    // for escrever e copiado antes (SparseGrid::ShareTiles).
    CanvasPtr snapshot = ShareCanvasSnapshot(canvas);
    if (!snapshot) {
        LOG_ERROR("IO", "Falha ao copiar canvas para autosave de {}", title.toStdString());
        return false;
    }
    docs_in_flight_.insert(doc_key);
    snapshot_stamps_[doc_key] = SnapshotStamp{&canvas, CanvasChangeStamp(canvas)};

    const uint64_t epoch = doc_epoch_[doc_key];
    ++pending_snapshots_;
    emit SnapshotSaveStarted(doc_key);

    QPointer<AutosaveManager> safe_this(this);
    QThreadPool::globalInstance()->start(
        [safe_this, doc_key, title, original_path, snapshot_path, snapshot = std::move(snapshot),
         epoch]() mutable {
            const bool ok = IsOk(DrawIO::Save(snapshot_path.toStdString(), *snapshot));
            QObject* app = QCoreApplication::instance();
            if (!app) {
                // Aplicacao em destruicao: nao ha UI para atualizar nem overlay para esconder.
                // O QPointer ja impede qualquer acesso a este objeto; OnCleanShutdown espera
                // o pool e remove o arquivo que este worker gravou.
                return;
            }
            // Volta para a thread da UI antes de tocar em active_snapshots_/journal/contador. O
            // snapshot vai junto e e liberado la, entre um evento e outro (contrato de
            // ShareCanvasSnapshot): um ladrilho antigo nunca some no meio de uma funcao da UI.
            QMetaObject::invokeMethod(app, [safe_this, doc_key, ok, title, original_path,
                                            snapshot_path, epoch, released = std::move(snapshot)]() {
                if (safe_this) {
                    safe_this->FinishSnapshot(doc_key, ok, title, original_path,
                                               snapshot_path, epoch);
                }
            });
        });
    return true;
}

void AutosaveManager::FinishPendingSnapshots() {
    if (pending_snapshots_ == 0) {
        return;
    }
    QThreadPool::globalInstance()->waitForDone();
    // O FinishSnapshot de cada worker espera na fila da aplicação.
    QCoreApplication::sendPostedEvents(QCoreApplication::instance(), QEvent::MetaCall);
}

void AutosaveManager::FinishSnapshot(int doc_key, bool success, const QString& title,
                                      const QString& original_path, const QString& snapshot_path,
                                      uint64_t epoch) {
    docs_in_flight_.erase(doc_key);
    // Documento salvo/fechado enquanto o worker rodava: descarta o resultado obsoleto.
    const bool obsolete = (doc_epoch_[doc_key] != epoch);
    if (obsolete) {
        RemoveSnapshotFile(snapshot_path);
        success = false;
    }
    if (!success) {
        snapshot_stamps_.erase(doc_key);   // nada gravado: o próximo tique tenta de novo
    }

    if (success) {
        const int64_t now = QDateTime::currentSecsSinceEpoch();
        bool found = false;
        for (auto& entry : active_snapshots_) {
            if (entry.autosave_path == snapshot_path) {
                entry.original_path = original_path;
                entry.title = title;
                entry.timestamp = now;
                found = true;
                break;
            }
        }
        if (!found) {
            RecoveryDocument doc{};
            doc.original_path = original_path;
            doc.title = title;
            doc.autosave_path = snapshot_path;
            doc.timestamp = now;
            active_snapshots_.push_back(doc);
        }
        WriteSessionJournal(active_snapshots_, true);
        LOG_DEBUG("IO", "Snapshot de autosave salvo: {} ({})", title.toStdString(),
                  snapshot_path.toStdString());
    } else if (!obsolete) {
        LOG_ERROR("IO", "Falha ao gravar snapshot de autosave para {}", title.toStdString());
    }

    emit SnapshotSaveFinished(doc_key, success);
    if (pending_snapshots_ > 0) {
        --pending_snapshots_;
    }
    if (pending_snapshots_ == 0) {
        emit AllSnapshotsFinished();
    }
}

void AutosaveManager::OnDocumentSaved(int doc_key) {
    ++doc_epoch_[doc_key];   // invalida qualquer worker em voo deste documento
    snapshot_stamps_.erase(doc_key);
    const QString snapshot_path = SnapshotPath(doc_key);

    RemoveSnapshotFile(snapshot_path);

    for (auto it = active_snapshots_.begin(); it != active_snapshots_.end(); ) {
        if (it->autosave_path == snapshot_path) {
            it = active_snapshots_.erase(it);
        } else {
            ++it;
        }
    }

    WriteSessionJournal(active_snapshots_, !active_snapshots_.empty());
}

void AutosaveManager::OnDocumentClosed(int doc_key) {
    OnDocumentSaved(doc_key);
}

void AutosaveManager::OnCleanShutdown() {
    Stop();
    for (auto& [index, epoch] : doc_epoch_) {
        ++epoch;   // nenhum worker tardio re-registra um snapshot apos a limpeza
    }

    // Um worker em voo termina o Commit()/rename DEPOIS da limpeza se nao esperarmos, recriando
    // snapshot_N.draw orfao (o FinishSnapshot enfileirado pode nunca rodar no shutdown).
    // waitForDone() garante que toda escrita acabou ANTES de removermos os arquivos.
    QThreadPool::globalInstance()->waitForDone();
    for (int doc_key : docs_in_flight_) {
        RemoveSnapshotFile(SnapshotPath(doc_key));
    }
    for (const auto& doc : active_snapshots_) {
        RemoveSnapshotFile(doc.autosave_path);
    }
    // Janelas que caíram: só sai do disco o que esta sessão chegou a reabrir.
    for (const QString& path : recovered_files_) {
        RemoveSnapshotFile(path);
    }
    if (!recovered_files_.empty()) {
        for (const AutosaveSlot& slot : abandoned_) {
            QFile::remove(slot.journal);
        }
    }
    recovered_files_.clear();
    active_snapshots_.clear();
    docs_in_flight_.clear();
    snapshot_stamps_.clear();
    pending_snapshots_ = 0;
    QFile::remove(slot_.journal);
    LOG_INFO("IO", "Encerramento limpo do autosave: snapshots e diário removidos.");
}

void AutosaveManager::WriteSessionJournal(const std::vector<RecoveryDocument>& docs, bool active) {
    QJsonObject root;
    root["session_active"] = active;

    QJsonArray arr;
    for (const auto& doc : docs) {
        QJsonObject obj;
        obj["original_path"] = doc.original_path;
        obj["title"] = doc.title;
        obj["autosave_path"] = doc.autosave_path;
        obj["timestamp"] = static_cast<qint64>(doc.timestamp);
        arr.append(obj);
    }
    root["documents"] = arr;

    QFile journal(slot_.journal);
    if (journal.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        journal.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        journal.flush();
    }
}

bool AutosaveManager::HasUnrecoveredSession() const {
    // Com snapshot desta sessão já gravado, o diário no disco é dela, não de uma interrompida.
    if (!active_snapshots_.empty()) {
        return false;
    }
    return !GetRecoveryDocuments().empty();
}

std::vector<RecoveryDocument> AutosaveManager::GetRecoveryDocuments() const {
    std::vector<RecoveryDocument> docs = ReadSessionJournal(slot_);
    for (const AutosaveSlot& slot : abandoned_) {
        for (RecoveryDocument& doc : ReadSessionJournal(slot)) {
            docs.push_back(std::move(doc));
        }
    }
    return docs;
}

void AutosaveManager::MarkRecovered(const RecoveryDocument& doc) {
    recovered_files_.push_back(doc.autosave_path);
}

void AutosaveManager::DiscardRecovery() {
    for (const RecoveryDocument& doc : GetRecoveryDocuments()) {
        RemoveSnapshotFile(doc.autosave_path);
    }
    QFile::remove(slot_.journal);
    for (const AutosaveSlot& slot : abandoned_) {
        QFile::remove(slot.journal);
    }
    LOG_INFO("IO", "Sessão de recuperação descartada com sucesso.");
}

} // namespace Draw
