#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QWidget;

namespace Draw {

// F37 — aviso de atualização pelas releases do GitHub. Só lê a tag e oferece a página para baixar;
// nada é baixado ou executado automaticamente.
inline constexpr char kUpdateLatestReleaseUrl[] =
    "https://api.github.com/repos/SrShadowy/DRAW/releases/latest";
// Fallback sem API (o limite anônimo do GitHub é 60 req/h por IP).
inline constexpr char kUpdateLatestPageUrl[] =
    "https://github.com/SrShadowy/DRAW/releases/latest";
inline constexpr char kUpdateFallbackDownloadUrl[] =
    "https://github.com/SrShadowy/DRAW/releases/latest";
inline constexpr int kUpdateRequestTimeoutMs = 10000;

// Tira o prefixo "v"/"V", espaços e o sufixo de pré-release/build ("-beta", "+build").
[[nodiscard]] QString NormalizeVersion(const QString& version);
// Compara por números separados por ponto: <0 se `a` < `b`, 0 se iguais, >0 se `a` > `b`.
[[nodiscard]] int CompareVersions(const QString& a, const QString& b);
[[nodiscard]] bool IsNewerVersion(const QString& candidate, const QString& current);

// Lê `tag_name` e `html_url` do JSON de releases/latest. false = JSON inválido ou sem tag.
[[nodiscard]] bool ParseLatestReleaseJson(const QByteArray& json, QString& tag, QString& release_url);
// Extrai a tag de ".../releases/tag/vX.Y.Z" (usado no fallback pela página).
[[nodiscard]] bool ParseTagFromReleaseUrl(const QString& url, QString& tag);

class UpdateChecker : public QObject {
    Q_OBJECT

public:
    // Resultado da consulta, para quem pediu a checagem manualmente.
    enum class CheckResult { UpToDate, Newer, Failed };
    using ResultCallback = std::function<void(CheckResult result, const QString& tag)>;

    explicit UpdateChecker(QObject* parent = nullptr);

    // GET assíncrono (não bloqueia a UI). Se a release for mais nova, abre um aviso não modal com
    // o botão "Baixar". Rede offline ou resposta inválida só registra no log.
    void CheckAndNotify(QWidget* dialog_parent, const QString& current_version);

    // Checagem manual (Preferências): faz o mesmo GET e sempre devolve o resultado no callback.
    // Se houver versão nova, o mesmo aviso com "Baixar" também aparece.
    void CheckNow(QWidget* dialog_parent, const QString& current_version, ResultCallback done);

private:
    void StartCheck(QWidget* dialog_parent, const QString& current_version, ResultCallback done);
    void RequestApi();
    void RequestPageFallback();
    void HandleApiReply(QNetworkReply* reply);
    void HandlePageReply(QNetworkReply* reply);
    void NotifyIfNewer(const QString& tag, const QString& release_url);
    void Complete(CheckResult result, const QString& tag);

    QNetworkAccessManager* network_ = nullptr;
    QWidget* dialog_parent_ = nullptr;
    QString current_version_;
    ResultCallback done_;
    bool in_flight_ = false;
};

} // namespace Draw
