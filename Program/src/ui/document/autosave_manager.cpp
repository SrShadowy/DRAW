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

// O diário é JSON no disco: só um caminho que resolve para dentro da pasta de autosave vale.
bool IsInsideAutosaveDir(const QString& autosave_dir, const QString& path) {
    if (path.isEmpty()) {
        return false;
    }
    const QString dir = QFileInfo(autosave_dir).canonicalFilePath();
    const QString file = QFileInfo(path).canonicalFilePath();
    return !dir.isEmpty() && !file.isEmpty() && file.startsWith(dir + QLatin1Char('/'));
}

} // namespace

AutosaveManager::AutosaveManager(QObject* parent)
    : QObject(parent), timer_(new QTimer(this)) {
    connect(timer_, &QTimer::timeout, this, &AutosaveManager::OnTimerTick);
    EnsureDirectoryExists();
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

QString AutosaveManager::GetAutosaveDir() const {
    QString app_data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (app_data.isEmpty()) {
        app_data = QDir::homePath() + "/.local/share/DRAW";
    }
    return app_data + "/autosave";
}

QString AutosaveManager::GetJournalPath() const {
    QString app_data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (app_data.isEmpty()) {
        app_data = QDir::homePath() + "/.local/share/DRAW";
    }
    return app_data + "/session_journal.json";
}

void AutosaveManager::EnsureDirectoryExists() {
    QDir dir(GetAutosaveDir());
    if (!dir.exists()) {
        dir.mkpath(".");
    }
}

bool AutosaveManager::HasChangedSinceSnapshot(int doc_index, const Canvas& canvas) const {
    const auto it = snapshot_stamps_.find(doc_index);
    return it == snapshot_stamps_.end() || it->second.canvas != &canvas ||
           it->second.stamp != CanvasChangeStamp(canvas);
}

bool AutosaveManager::SaveSnapshot(int doc_index, const QString& title,
                                   const QString& original_path, const Canvas& canvas) {
    // Guarda ANTES do snapshot: um tick pulado nao deve pagar nada.
    if (docs_in_flight_.count(doc_index) != 0) {
        return false;   // worker anterior ainda grava o mesmo snapshot; este tick e ignorado
    }

    EnsureDirectoryExists();
    const QString snapshot_name = QString("snapshot_%1.draw").arg(doc_index);
    const QString snapshot_path = GetAutosaveDir() + "/" + snapshot_name;

    // Snapshot NA THREAD DA UI, dividindo os ladrilhos com o documento (sem copiar pixel). O worker
    // so le o snapshot; o documento vivo pode continuar sendo desenhado, porque cada ladrilho que ele
    // for escrever e copiado antes (SparseGrid::ShareTiles).
    CanvasPtr snapshot = ShareCanvasSnapshot(canvas);
    if (!snapshot) {
        LOG_ERROR("IO", "Falha ao copiar canvas para autosave de {}", title.toStdString());
        return false;
    }
    docs_in_flight_.insert(doc_index);
    snapshot_stamps_[doc_index] = SnapshotStamp{&canvas, CanvasChangeStamp(canvas)};

    const uint64_t epoch = doc_epoch_[doc_index];
    ++pending_snapshots_;
    emit SnapshotSaveStarted(doc_index);

    QPointer<AutosaveManager> safe_this(this);
    QThreadPool::globalInstance()->start(
        [safe_this, doc_index, title, original_path, snapshot_path, snapshot = std::move(snapshot),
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
            QMetaObject::invokeMethod(app, [safe_this, doc_index, ok, title, original_path,
                                            snapshot_path, epoch, released = std::move(snapshot)]() {
                if (safe_this) {
                    safe_this->FinishSnapshot(doc_index, ok, title, original_path,
                                               snapshot_path, epoch);
                }
            });
        });
    return true;
}

void AutosaveManager::FinishSnapshot(int doc_index, bool success, const QString& title,
                                      const QString& original_path, const QString& snapshot_path,
                                      uint64_t epoch) {
    docs_in_flight_.erase(doc_index);
    // Documento salvo/fechado enquanto o worker rodava: descarta o resultado obsoleto.
    const bool obsolete = (doc_epoch_[doc_index] != epoch);
    if (obsolete) {
        QFile::remove(snapshot_path);
        success = false;
    }
    if (!success) {
        snapshot_stamps_.erase(doc_index);   // nada gravado: o próximo tique tenta de novo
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

    emit SnapshotSaveFinished(doc_index, success);
    if (pending_snapshots_ > 0) {
        --pending_snapshots_;
    }
    if (pending_snapshots_ == 0) {
        emit AllSnapshotsFinished();
    }
}

void AutosaveManager::OnDocumentSaved(int doc_index) {
    ++doc_epoch_[doc_index];   // invalida qualquer worker em voo deste documento
    snapshot_stamps_.erase(doc_index);
    QString snapshot_name = QString("snapshot_%1.draw").arg(doc_index);
    QString snapshot_path = GetAutosaveDir() + "/" + snapshot_name;

    QFile::remove(snapshot_path);

    for (auto it = active_snapshots_.begin(); it != active_snapshots_.end(); ) {
        if (it->autosave_path == snapshot_path) {
            it = active_snapshots_.erase(it);
        } else {
            ++it;
        }
    }

    WriteSessionJournal(active_snapshots_, !active_snapshots_.empty());
}

void AutosaveManager::OnDocumentClosed(int doc_index) {
    OnDocumentSaved(doc_index);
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
    for (int doc_index : docs_in_flight_) {
        QFile::remove(GetAutosaveDir() + QString("/snapshot_%1.draw").arg(doc_index));
    }
    for (const auto& doc : active_snapshots_) {
        QFile::remove(doc.autosave_path);
    }
    active_snapshots_.clear();
    docs_in_flight_.clear();
    snapshot_stamps_.clear();
    pending_snapshots_ = 0;
    WriteSessionJournal({}, false);
    QFile::remove(GetJournalPath());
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

    QFile journal(GetJournalPath());
    if (journal.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        journal.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        journal.flush();
    }
}

std::vector<RecoveryDocument> AutosaveManager::ReadSessionJournal() const {
    std::vector<RecoveryDocument> list;
    QFile journal(GetJournalPath());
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
        if (IsInsideAutosaveDir(GetAutosaveDir(), path) && QFile::exists(path)) {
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

bool AutosaveManager::HasUnrecoveredSession() const {
    // Com snapshot desta sessão já gravado, o diário no disco é dela, não de uma interrompida.
    if (!active_snapshots_.empty()) {
        return false;
    }
    auto docs = ReadSessionJournal();
    return !docs.empty();
}

std::vector<RecoveryDocument> AutosaveManager::GetRecoveryDocuments() const {
    return ReadSessionJournal();
}

void AutosaveManager::DiscardRecovery() {
    auto docs = ReadSessionJournal();
    for (const auto& doc : docs) {
        QFile::remove(doc.autosave_path);
    }
    QFile::remove(GetJournalPath());
    LOG_INFO("IO", "Sessão de recuperação descartada com sucesso.");
}

} // namespace Draw
