#include "update_checker.hpp"
#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QUrl>
#include <algorithm>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr qint64 kMaxReleaseJsonBytes = 1024 * 1024;

// Separa "1.2.3-beta" em {1, 2, 3}. Segmento não numérico vira 0.
std::vector<int> VersionParts(const QString& version) {
    std::vector<int> parts;
    const QString normalized = NormalizeVersion(version);
    for (const QString& part : normalized.split(QLatin1Char('.'))) {
        parts.push_back(part.toInt());
    }
    return parts;
}

// O html_url vem da rede: só abre release do próprio repositório, em https.
bool IsTrustedReleaseUrl(const QString& text) {
    if (text.isEmpty()) {
        return false;
    }
    const QUrl url(text);
    if (!url.isValid() || url.scheme() != QStringLiteral("https")) {
        return false;
    }
    if (url.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    // Só /releases/: anexo de comentário já teve endereço dentro do repositório. E o navegador
    // resolve os "..", que sairiam dele.
    const QString path = url.path();
    return path.startsWith(QStringLiteral("/SrShadowy/DRAW/releases/")) && !path.contains(QStringLiteral(".."));
}

} // namespace

QString NormalizeVersion(const QString& version) {
    QString text = version.trimmed();
    if (text.startsWith(QLatin1Char('v')) || text.startsWith(QLatin1Char('V'))) {
        text.remove(0, 1);
    }
    const qsizetype dash = text.indexOf(QLatin1Char('-'));
    const qsizetype plus = text.indexOf(QLatin1Char('+'));
    qsizetype suffix = -1;
    if (dash >= 0 && plus >= 0) {
        suffix = std::min(dash, plus);
    } else {
        suffix = std::max(dash, plus);
    }
    if (suffix >= 0) {
        text.truncate(suffix);
    }
    return text.trimmed();
}

int CompareVersions(const QString& a, const QString& b) {
    const std::vector<int> left = VersionParts(a);
    const std::vector<int> right = VersionParts(b);
    const size_t count = std::max(left.size(), right.size());
    for (size_t i = 0; i < count; ++i) {
        const int l = i < left.size() ? left[i] : 0;
        const int r = i < right.size() ? right[i] : 0;
        if (l != r) {
            return l < r ? -1 : 1;
        }
    }
    return 0;
}

bool IsNewerVersion(const QString& candidate, const QString& current) {
    return CompareVersions(candidate, current) > 0;
}

bool ParseLatestReleaseJson(const QByteArray& json, QString& tag, QString& release_url) {
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString parsed_tag = obj.value(QStringLiteral("tag_name")).toString();
    if (parsed_tag.isEmpty()) {
        return false;
    }
    QString parsed_url = obj.value(QStringLiteral("html_url")).toString();
    if (!IsTrustedReleaseUrl(parsed_url)) {
        parsed_url = QString::fromLatin1(kUpdateFallbackDownloadUrl);
    }
    tag = parsed_tag;
    release_url = parsed_url;
    return true;
}

bool ParseTagFromReleaseUrl(const QString& url, QString& tag) {
    const QString marker = QStringLiteral("/releases/tag/");
    const qsizetype at = url.indexOf(marker);
    if (at < 0) {
        return false;
    }
    QString rest = url.mid(at + marker.size());
    for (const QChar terminator : {QLatin1Char('?'), QLatin1Char('#'), QLatin1Char('/')}) {
        const qsizetype cut = rest.indexOf(terminator);
        if (cut >= 0) {
            rest.truncate(cut);
        }
    }
    if (rest.isEmpty()) {
        return false;
    }
    tag = rest;
    return true;
}

UpdateChecker::UpdateChecker(QObject* parent) : QObject(parent) {}

void UpdateChecker::CheckAndNotify(QWidget* dialog_parent, const QString& current_version) {
    StartCheck(dialog_parent, current_version, {});
}

void UpdateChecker::CheckNow(QWidget* dialog_parent, const QString& current_version,
                             ResultCallback done) {
    StartCheck(dialog_parent, current_version, std::move(done));
}

void UpdateChecker::StartCheck(QWidget* dialog_parent, const QString& current_version,
                               ResultCallback done) {
    if (in_flight_) {
        return;
    }
    in_flight_ = true;
    dialog_parent_ = dialog_parent;
    current_version_ = current_version;
    done_ = std::move(done);
    if (!network_) {
        network_ = new QNetworkAccessManager(this);
    }
    RequestApi();
}

void UpdateChecker::RequestApi() {
    QNetworkRequest request{QUrl(QString::fromLatin1(kUpdateLatestReleaseUrl))};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DRAW-UpdateCheck"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(kUpdateRequestTimeoutMs);

    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { HandleApiReply(reply); });
}

void UpdateChecker::HandleApiReply(QNetworkReply* reply) {
    reply->deleteLater();

    QString tag;
    QString release_url;
    const bool ok = reply->error() == QNetworkReply::NoError &&
                    ParseLatestReleaseJson(reply->read(kMaxReleaseJsonBytes), tag, release_url);
    if (ok) {
        NotifyIfNewer(tag, release_url);
        return;
    }
    LOG_DEBUG("Update", "API do GitHub indisponível ({}); tentando a página de releases",
              reply->errorString().toStdString());
    RequestPageFallback();
}

void UpdateChecker::RequestPageFallback() {
    QNetworkRequest request{QUrl(QString::fromLatin1(kUpdateLatestPageUrl))};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DRAW-UpdateCheck"));
    request.setTransferTimeout(kUpdateRequestTimeoutMs);
    // A página responde 302 com a tag no Location; ler sem baixar o HTML.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);

    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { HandlePageReply(reply); });
}

void UpdateChecker::HandlePageReply(QNetworkReply* reply) {
    reply->deleteLater();

    QString tag;
    const QString location = QString::fromLatin1(reply->rawHeader("Location"));
    if (!ParseTagFromReleaseUrl(location, tag)) {
        LOG_DEBUG("Update", "Página de releases sem redirecionamento ({})",
                  reply->errorString().toStdString());
        Complete(CheckResult::Failed, {});
        return;
    }
    NotifyIfNewer(tag, QString::fromLatin1(kUpdateFallbackDownloadUrl));
}

void UpdateChecker::NotifyIfNewer(const QString& tag, const QString& release_url) {
    if (!IsNewerVersion(tag, current_version_)) {
        LOG_DEBUG("Update", "Já está na última versão (local {}, release {})",
                  current_version_.toStdString(), tag.toStdString());
        Complete(CheckResult::UpToDate, tag);
        return;
    }

    LOG_INFO("Update", "Nova versão disponível: {} (local {})", tag.toStdString(),
             current_version_.toStdString());

    auto* box = new QMessageBox(dialog_parent_);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowTitle(UiText::tr("Atualização disponível"));
    box->setIcon(QMessageBox::Information);
    box->setTextFormat(Qt::PlainText);
    box->setText(UiText::tr("A versão %1 do DRAW está disponível.\nVocê está na %2.")
                     .arg(NormalizeVersion(tag), NormalizeVersion(current_version_)));
    box->setInformativeText(
        UiText::tr("Nada foi baixado. Use \"Baixar\" para abrir a página da release no navegador."));
    QPushButton* download = box->addButton(UiText::tr("Baixar"), QMessageBox::AcceptRole);
    box->addButton(UiText::tr("Depois"), QMessageBox::RejectRole);
    connect(download, &QPushButton::clicked, box, [release_url]() {
        QDesktopServices::openUrl(QUrl(release_url));
    });
    box->open();

    Complete(CheckResult::Newer, tag);
}

void UpdateChecker::Complete(CheckResult result, const QString& tag) {
    in_flight_ = false;
    if (!done_) {
        return;
    }
    ResultCallback done = std::move(done_);
    done_ = {};
    done(result, tag);
}

} // namespace Draw
