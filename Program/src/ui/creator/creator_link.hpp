#pragma once

// A conversa entre o DRAW e o Criador, que é o mesmo programa rodando noutro processo: ele monta uma
// segunda janela do DRAW para fotografar, e duas no mesmo processo dividiriam ajustes e recuperação.
// Se um dos dois fechar, o outro segue: a escolha também está gravada em disco.

#include <QByteArray>
#include <QElapsedTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>

class StartMain;

namespace Draw::Creator {

// Argumentos com que o DRAW se abre como Criador.
inline constexpr char kCreatorArgument[] = "--criador";
inline constexpr char kAnswerToArgument[] = "--avisar";

// Lado do DRAW: abre o Criador e aplica o que ele mandar.
class CreatorHost : public QObject {
    Q_OBJECT

public:
    // `request`: a interface a editar, como em InstallInterface. Vazio: a que está em uso.
    static void Open(StartMain& window, const QString& request = {});
    [[nodiscard]] static CreatorHost& Of(StartMain& window);

    // Vazio quando não deu para abrir o canal.
    [[nodiscard]] QString Listen();

private:
    explicit CreatorHost(StartMain& window);
    void Launch(const QString& request);
    void Welcome();
    void Read();
    void Obey(const QByteArray& line);

    StartMain& window_;
    // Antes do server_: ao fechar o DRAW, o server_ derruba a conexão, e o aviso disso ainda mexe aqui.
    QPointer<QLocalSocket> creator_;
    QLocalServer server_;
    QElapsedTimer launched_;   // dois cliques seguidos não abrem dois
};

// Lado do Criador: conta ao DRAW o que foi salvo e o que passou a valer.
class DrawLink : public QObject {
    Q_OBJECT

public:
    explicit DrawLink(const QString& server, QObject* parent = nullptr);
    void SayUsed(const QString& request);
    void SaySaved(const QString& path);

signals:
    void showAsked();   // pediram o Criador de novo: ele já está aberto

private:
    void Say(const char* verb, const QString& what);

    QLocalSocket socket_;
};

} // namespace Draw::Creator
