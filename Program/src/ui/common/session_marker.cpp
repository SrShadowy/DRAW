#include "session_marker.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <utility>

namespace Draw {

namespace {

constexpr int kMaxSessions = 32;   // janelas do DRAW abertas ao mesmo tempo
constexpr const char* kCrashedLogName = "draw.queda.log";

} // namespace

bool SessionMarker::Begin(const QString& folder) {
    bool crashed = false;
    for (int number = 1; number <= kMaxSessions; ++number) {
        const QString path = QDir(folder).filePath(QStringLiteral("sessao_%1.lock").arg(number));
        const bool left_behind = QFile::exists(path);
        if (lock_ && !left_behind) {
            continue;   // esta sessão já tem a sua: das outras só interessam as que ficaram
        }
        auto lock = std::make_unique<QLockFile>(path);
        lock->setStaleLockTime(0);   // vence só com a morte do processo, nunca pela idade
        if (!lock->tryLock()) {
            continue;   // outra janela aberta agora
        }
        crashed = crashed || left_behind;
        if (!lock_) {
            lock_ = std::move(lock);
        }
    }
    return crashed;
}

QString KeepCrashedLog(const QString& log) {
    const QString kept = QFileInfo(log).dir().filePath(QString::fromLatin1(kCrashedLogName));
    if (!QFile::exists(log)) {
        return {};
    }
    QFile::remove(kept);
    return QFile::copy(log, kept) ? kept : QString();
}

} // namespace Draw
