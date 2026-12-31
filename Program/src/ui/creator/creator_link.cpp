#include "creator_link.hpp"

#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"
#include "../interface/interface_startup.hpp"
#include "../interface/layout_picker.hpp"
#include "../main_window/startmain.h"
#include <QCoreApplication>
#include <QProcess>
#include <QStatusBar>
#include <QUuid>

namespace Draw::Creator {

namespace {

constexpr char kUsed[] = "usar";
constexpr char kSaved[] = "salva";
constexpr char kShow[] = "mostrar";
constexpr char kSeparator = '\t';
constexpr int kMessageMs = 6000;
constexpr int kStartingMs = 8000;   // até aqui, ainda pode estar abrindo

// No AppImage o executável some junto com o DRAW; o pacote continua lá.
QString ThisProgram() {
    const QString package = qEnvironmentVariable("APPIMAGE");
    return package.isEmpty() ? QCoreApplication::applicationFilePath() : package;
}

} // namespace

CreatorHost::CreatorHost(StartMain& window) : QObject(&window), window_(window) {
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, &CreatorHost::Welcome);
}

CreatorHost& CreatorHost::Of(StartMain& window) {
    auto* host = window.findChild<CreatorHost*>(Qt::FindDirectChildrenOnly);
    return host ? *host : *new CreatorHost(window);
}

void CreatorHost::Open(StartMain& window, const QString& request) {
    Of(window).Launch(request);
}

QString CreatorHost::Listen() {
    if (!server_.isListening() &&
        !server_.listen(QStringLiteral("draw-") + QUuid::createUuid().toString(QUuid::WithoutBraces))) {
        LOG_WARN("Interface", "Sem canal com o Criador ({}): o que ele mudar vale na próxima abertura.",
                 server_.errorString().toStdString());
        return {};
    }
    return server_.serverName();
}

void CreatorHost::Launch(const QString& request) {
    if (creator_) {
        creator_->write(QByteArray(kShow) + '\n');
        window_.statusBar()->showMessage(UiText::tr("O Criador de interface já está aberto."), kMessageMs);
        return;
    }
    if (launched_.isValid() && launched_.elapsed() < kStartingMs) {
        return;
    }
    QStringList arguments{QLatin1String(kCreatorArgument), request};
    if (const QString name = Listen(); !name.isEmpty()) {
        arguments << QLatin1String(kAnswerToArgument) << name;
    }
    if (!QProcess::startDetached(ThisProgram(), arguments)) {
        LOG_WARN("Interface", "O Criador não abriu: {}", ThisProgram().toStdString());
        window_.statusBar()->showMessage(UiText::tr("Não deu para abrir o Criador de interface."), kMessageMs);
        return;
    }
    launched_.start();
    window_.statusBar()->showMessage(UiText::tr("Abrindo o Criador de interface…"), kMessageMs);
}

void CreatorHost::Welcome() {
    while (QLocalSocket* guest = server_.nextPendingConnection()) {
        creator_ = guest;
        launched_.invalidate();
        connect(guest, &QLocalSocket::readyRead, this, &CreatorHost::Read);
        connect(guest, &QLocalSocket::disconnected, guest, &QObject::deleteLater);
        connect(guest, &QLocalSocket::disconnected, this, [this, guest]() {
            if (creator_ == guest) {
                creator_.clear();
            }
        });
    }
}

void CreatorHost::Read() {
    auto* guest = qobject_cast<QLocalSocket*>(sender());
    while (guest && guest->canReadLine()) {
        Obey(guest->readLine().trimmed());
    }
}

void CreatorHost::Obey(const QByteArray& line) {
    const qsizetype cut = line.indexOf(kSeparator);
    const QByteArray verb = line.left(cut);
    const QString what = cut < 0 ? QString() : QString::fromUtf8(line.mid(cut + 1));
    const bool in_use = !what.isEmpty() && Zones::InstalledRequest(window_) == what;
    if (verb == kSaved) {
        Zones::RefreshLayoutPicker(window_);
    }
    if (verb != kUsed && !(verb == kSaved && in_use)) {
        return;   // salvar uma que não está em uso não muda nada aqui
    }
    if (Zones::InstallInterface(window_, what)) {
        window_.statusBar()->showMessage(UiText::tr("Interface atualizada pelo Criador."), kMessageMs);
    }
}

DrawLink::DrawLink(const QString& server, QObject* parent) : QObject(parent) {
    connect(&socket_, &QLocalSocket::readyRead, this, [this]() {
        while (socket_.canReadLine()) {
            if (socket_.readLine().trimmed() == kShow) {
                emit showAsked();
            }
        }
    });
    if (!server.isEmpty()) {
        socket_.connectToServer(server);
    }
}

void DrawLink::SayUsed(const QString& request) {
    Say(kUsed, request);
}

void DrawLink::SaySaved(const QString& path) {
    Say(kSaved, path);
}

void DrawLink::Say(const char* verb, const QString& what) {
    if (socket_.state() == QLocalSocket::ConnectedState) {
        socket_.write(QByteArray(verb) + kSeparator + what.toUtf8() + '\n');
        socket_.flush();   // a pessoa pode fechar o Criador logo em seguida
    }
}

} // namespace Draw::Creator
