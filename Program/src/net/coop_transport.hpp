#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

namespace Draw::Coop {

// Um fio de bytes entre duas pontas, em ordem e sem perda. É tudo o que a CoopConnection sabe da
// rede: quadros, filas, cifra e prazos ficam nela, iguais em qualquer transporte.
//
// Contrato: a divisão dos bytes não significa nada. O que saiu num Write pode chegar em vários
// pedaços, ou junto com o seguinte.
class CoopTransport : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // Começa a conectar (lado do convidado). Quem veio de um CoopListener já está aberto.
    virtual void Open() = 0;
    [[nodiscard]] virtual bool IsOpen() const = 0;

    virtual void Write(const char* data, qint64 size) = 0;
    // Aceito por Write e ainda não entregue ao sistema: é por aqui que o envio sabe a hora de esperar.
    [[nodiscard]] virtual qint64 BytesToWrite() const = 0;

    [[nodiscard]] virtual QByteArray Read(qint64 max_bytes) = 0;
    [[nodiscard]] virtual qint64 BytesAvailable() const = 0;
    // Teto do que fica guardado à espera de Read (0 = sem teto). Cheio, quem manda tem de esperar do
    // lado de lá: não vale crescer na memória nem descartar.
    virtual void SetReadBufferBytes(qint64 bytes) = 0;

    // Entrega o que falta e fecha; termina em Closed().
    virtual void Finish() = 0;
    // Corta já, sem entregar o que falta.
    virtual void Abort() = 0;

    // Quem está do outro lado, para os limites de tentativas e de conexões: a mesma origem dá sempre
    // o mesmo texto.
    [[nodiscard]] virtual QString PeerKey() const = 0;
    // Por que não abriu, em texto para a pessoa. Vazio = sem motivo próprio, uma queda comum.
    [[nodiscard]] virtual QString FailureReason() const { return {}; }

signals:
    void Opened();
    void ReadyRead();
    void Written();   // saíram bytes da fila
    void Closed();    // fechou ou nem chegou a abrir; pode vir mais de uma vez
};

// De onde chegam os convidados de uma sala.
class CoopListener : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    [[nodiscard]] virtual bool Listen(QString& error) = 0;
    [[nodiscard]] virtual bool IsListening() const = 0;
    // Para de aceitar. Quem já entrou continua ligado.
    virtual void Close() = 0;
    // O próximo que chegou, ou nulo. Quem recebe passa a ser o dono.
    [[nodiscard]] virtual CoopTransport* TakePending() = 0;

signals:
    void Arrived();
};

} // namespace Draw::Coop
