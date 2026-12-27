// A abertura seguinte percebe a sessão que morreu sem avisar (ui/common/session_marker). O teste chama
// a si mesmo num processo à parte, que marca a sessão e é encerrado sem passar por destrutor nenhum.
#include "../src/ui/common/session_marker.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace Draw;

namespace {

QByteArray ReadAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void WriteAll(const QString& path, const QByteArray& text) {
    QFile file(path);
    const bool opened = file.open(QIODevice::WriteOnly);
    assert(opened);
    file.write(text);
}

void DieInSession(const QString& folder) {
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("SessionMarker"), folder});
    const bool ended = child.waitForFinished();
    assert(ended);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc == 2) {
        SessionMarker dying;
        (void)dying.Begin(QString::fromLocal8Bit(argv[1]));
        std::_Exit(3);
    }
    QTemporaryDir temp;
    const QString folder = temp.path();

    {
        SessionMarker first;
        const bool first_crashed = first.Begin(folder);
        assert(!first_crashed && "pasta nova: ninguém caiu");
        SessionMarker second;
        const bool second_crashed = second.Begin(folder);
        assert(!second_crashed && "duas janelas abertas não são uma queda");
    }
    SessionMarker after_clean;
    const bool clean = after_clean.Begin(folder);
    assert(!clean && "as duas fecharam direito");

    DieInSession(folder);   // com esta sessão ainda aberta: a marca dela não atrapalha
    SessionMarker after_crash;
    const bool crashed = after_crash.Begin(folder);
    assert(crashed);
    after_crash.End();
    SessionMarker again;
    const bool told_twice = again.Begin(folder);
    assert(!told_twice && "a mesma queda só é avisada uma vez");

    const QString log = QDir(folder).filePath("draw.log.1");
    assert(KeepCrashedLog(log).isEmpty());
    for (const char* text : {"primeira queda", "segunda queda"}) {
        WriteAll(log, text);
        const QString kept = KeepCrashedLog(log);
        assert(!kept.isEmpty() && ReadAll(kept) == text && ReadAll(log) == text);
    }
    std::cout << "SessionMarker: OK\n";
    return 0;
}
