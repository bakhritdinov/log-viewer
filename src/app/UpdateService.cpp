#include "app/UpdateService.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace lv {

UpdateService::UpdateService(QObject* parent) : QObject(parent)
{
    // Restore the last-known release from disk so the banner appears immediately
    // on startup, before the network check finishes (or even if we're offline).
    loadCachedRelease();
}

QString UpdateService::currentVersion() const { return QStringLiteral(APP_VERSION); }

void UpdateService::setAutoCheck(bool on)
{
    if (autoCheck() == on) return;
    m_settings.setValue("update/autoCheck", on);
    emit autoCheckChanged();
}

QString UpdateService::lastCheckText() const
{
    const qint64 ms = m_settings.value("update/lastCheckMs").toLongLong();
    return ms > 0 ? QLocale().toString(QDateTime::fromMSecsSinceEpoch(ms), QLocale::ShortFormat) : QString();
}

bool UpdateService::canInstallInPlace() const
{
#if defined(Q_OS_LINUX)
    // On Linux we can only auto-replace when the running binary is itself an AppImage.
    // For .deb/PPA installs we fall back to opening the release page.
    return !qEnvironmentVariableIsEmpty("APPIMAGE");
#else
    return true;
#endif
}

QString UpdateService::stateString() const
{
    switch (m_state) {
        case Idle: return "idle";
        case Checking: return "checking";
        case UpToDate: return "uptodate";
        case UpdateAvailable: return "available";
        case Downloading: return "downloading";
        case ReadyToInstall: return "ready";
        case Failed: return "failed";
    }
    return "idle";
}

void UpdateService::setState(State s, const QString& error)
{
    if (m_state == s && error == m_error) return;
    m_state = s;
    m_error = error;
    emit stateChanged();
}

void UpdateService::checkForUpdates() { runCheck(false); }
void UpdateService::forceCheck() { runCheck(true); }

void UpdateService::runCheck(bool force)
{
    if (m_state == Checking || m_state == Downloading) return;

    if (!force) {
        const qint64 lastMs = m_settings.value("update/lastCheckMs").toLongLong();
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        if (lastMs > 0 && (nowMs - lastMs) < kMinAutoCheckMs) {
            // Throttled — leave whatever state the cached banner already set.
            return;
        }
    }

    setState(Checking);

    QUrl url = m_api;
    url.setPath(QStringLiteral("/repos/%1/releases/latest").arg(QStringLiteral(GITHUB_REPO)));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("LogViewer/") + APP_VERSION);
    req.setRawHeader("Accept", "application/vnd.github+json");

    // Conditional request — GitHub returns 304 Not Modified for unchanged
    // releases, and those don't count against the 60/hour rate limit.
    const QString etag = m_settings.value("update/etag").toString();
    if (!etag.isEmpty()) {
        req.setRawHeader("If-None-Match", etag.toUtf8());
    }

    if (m_currentReply) m_currentReply->abort();
    m_currentReply = m_nam.get(req);
    connect(m_currentReply, &QNetworkReply::finished, this, &UpdateService::onCheckFinished);
}

void UpdateService::onCheckFinished()
{
    if (!m_currentReply) return;
    QNetworkReply* reply = m_currentReply;
    m_currentReply = nullptr;

    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || (httpStatus != 200 && httpStatus != 304)) {
        // The API refuses past 60 requests an hour per address (403 / 429) —
        // an office behind one address runs out of them — or is down: the
        // release page tells the latest version too.
        const QString error = reply->errorString();
        reply->deleteLater();
        checkLatestPage(error);
        return;
    }

    // Successful round-trip (200 or 304) — throttle the next auto check.
    m_settings.setValue("update/lastCheckMs", QDateTime::currentMSecsSinceEpoch());

    if (httpStatus == 304) {
        reply->deleteLater();
        // Nothing changed upstream. If we had a cached release, it's still the
        // current one — keep showing the banner. Otherwise we're up to date.
        setState(m_latestVersion.isEmpty() ? UpToDate : UpdateAvailable);
        return;
    }

    const QByteArray etag = reply->rawHeader("ETag");
    const QByteArray body = reply->readAll();
    reply->deleteLater();

    QJsonDocument doc = QJsonDocument::fromJson(body);
    QJsonObject release = doc.object();

    QString tag = release.value("tag_name").toString();
    if (tag.startsWith('v')) tag = tag.mid(1);
    if (tag.isEmpty()) {
        setState(Failed, QStringLiteral("Empty tag_name in response."));
        return;
    }

    QString assetName, assetUrl;
    pickAssetForPlatform(release.value("assets").toArray(), assetName, assetUrl);
    applyRelease(tag, release.value("body").toString(), release.value("html_url").toString(), assetUrl, etag);
}

void UpdateService::applyRelease(const QString& tag, const QString& notes, const QString& pageUrl,
                                 const QString& assetUrl, const QByteArray& etag)
{
    m_latestVersion = tag;
    m_releaseNotes = notes;
    m_releaseUrl = pageUrl;

    if (compareVersions(currentVersion(), tag) >= 0) {
        // We've caught up — drop the stale cache so we don't restore a banner
        // for an old release next time.
        clearCachedRelease();
        m_latestVersion.clear();
        emit metadataChanged();
        setState(UpToDate);
        return;
    }

    m_assetUrl = assetUrl;
    m_assetName = assetUrl.isEmpty() ? QString() : QUrl(assetUrl).fileName();
    saveCachedRelease(etag);
    emit metadataChanged();
    setState(UpdateAvailable);
}

void UpdateService::setEndpoints(const QUrl& api, const QUrl& site)
{
    m_api = api;
    m_site = site;
}

QString UpdateService::platformAssetName()
{
#if defined(Q_OS_MACOS)
    return QStringLiteral("LogViewer-macOS-Universal.dmg");
#elif defined(Q_OS_WIN)
    return QStringLiteral("LogViewer-Windows-x64.exe");
#elif defined(Q_OS_LINUX)
    return qEnvironmentVariableIsEmpty("APPIMAGE") ? QString() : QStringLiteral("LogViewer-Linux.AppImage");
#else
    return {};
#endif
}

// github.com/<repo>/releases/latest redirects to …/releases/tag/<tag>; it
// isn't the API and its limit. The release notes aren't there.
void UpdateService::checkLatestPage(const QString& apiError)
{
    m_apiError = apiError;
    QUrl url = m_site;
    url.setPath(QStringLiteral("/%1/releases/latest").arg(QStringLiteral(GITHUB_REPO)));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("LogViewer/") + APP_VERSION);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    m_currentReply = m_nam.head(req);
    connect(m_currentReply, &QNetworkReply::finished, this, &UpdateService::onLatestPageFinished);
}

void UpdateService::onLatestPageFinished()
{
    if (!m_currentReply) return;
    QNetworkReply* reply = m_currentReply;
    m_currentReply = nullptr;
    reply->deleteLater();

    // As sent: the parsed header drops a relative address.
    const QUrl location = reply->url().resolved(QUrl::fromEncoded(reply->rawHeader("Location")));
    const QString marker = QStringLiteral("/releases/tag/");
    const QString path = location.path();
    const qsizetype at = path.indexOf(marker);
    QString tag = at >= 0 ? path.mid(at + marker.size()) : QString();
    if (tag.isEmpty()) {
        setState(Failed, m_apiError);   // the API's reason: the page only stood in for it
        return;
    }
    m_settings.setValue("update/lastCheckMs", QDateTime::currentMSecsSinceEpoch());

    QString assetUrl;
    if (const QString asset = platformAssetName(); !asset.isEmpty()) {
        QUrl download = m_site;
        download.setPath(QStringLiteral("/%1/releases/download/%2/%3").arg(QStringLiteral(GITHUB_REPO), tag, asset));
        assetUrl = download.toString();
    }
    if (tag.startsWith('v')) tag = tag.mid(1);
    applyRelease(tag, QString(), location.toString(), assetUrl, {});
}

void UpdateService::loadCachedRelease()
{
    const QString cachedVersion = m_settings.value("update/latestVersion").toString();
    if (cachedVersion.isEmpty()) return;

    // Already running at-or-past the cached version — wipe and start clean.
    if (compareVersions(currentVersion(), cachedVersion) >= 0) {
        clearCachedRelease();
        return;
    }

    m_latestVersion = cachedVersion;
    m_releaseNotes = m_settings.value("update/releaseNotes").toString();
    m_releaseUrl = m_settings.value("update/releaseUrl").toString();
    m_assetName = m_settings.value("update/assetName").toString();
    m_assetUrl = m_settings.value("update/assetUrl").toString();
    emit metadataChanged();
    setState(UpdateAvailable);
}

void UpdateService::saveCachedRelease(const QByteArray& etag)
{
    if (!etag.isEmpty()) m_settings.setValue("update/etag", QString::fromUtf8(etag));
    m_settings.setValue("update/latestVersion", m_latestVersion);
    m_settings.setValue("update/releaseNotes", m_releaseNotes);
    m_settings.setValue("update/releaseUrl", m_releaseUrl);
    m_settings.setValue("update/assetName", m_assetName);
    m_settings.setValue("update/assetUrl", m_assetUrl);
}

void UpdateService::clearCachedRelease()
{
    m_settings.remove("update/etag");
    m_settings.remove("update/latestVersion");
    m_settings.remove("update/releaseNotes");
    m_settings.remove("update/releaseUrl");
    m_settings.remove("update/assetName");
    m_settings.remove("update/assetUrl");
}

void UpdateService::pickAssetForPlatform(const QJsonArray& assets, QString& outName, QString& outUrl) const
{
    outName.clear();
    outUrl.clear();

    auto matchSuffix = [&](const QString& suffix) {
        for (const auto& v : assets) {
            QJsonObject o = v.toObject();
            const QString name = o.value("name").toString();
            if (name.endsWith(suffix, Qt::CaseInsensitive)) {
                outName = name;
                outUrl = o.value("browser_download_url").toString();
                return true;
            }
        }
        return false;
    };

#if defined(Q_OS_MACOS)
    matchSuffix(".dmg");
#elif defined(Q_OS_WIN)
    matchSuffix(".exe");
#elif defined(Q_OS_LINUX)
    if (!qEnvironmentVariableIsEmpty("APPIMAGE")) {
        matchSuffix(".AppImage");
    }
    // Else: leave empty — UI will route to openReleasePage().
#endif
}

void UpdateService::downloadUpdate()
{
    if (m_state != UpdateAvailable && m_state != Failed) return;
    if (m_assetUrl.isEmpty()) {
        openReleasePage();
        return;
    }

    setState(Downloading);
    m_downloaded = 0;
    m_total = 0;
    emit downloadProgressChanged();

    const QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(downloadsDir);
    m_downloadedFile = QDir(downloadsDir).absoluteFilePath(m_assetName);

    QNetworkRequest req((QUrl(m_assetUrl)));
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("LogViewer/") + APP_VERSION);
    // GitHub asset download redirects through codeload.github.com / s3 — follow them.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    if (m_currentReply) m_currentReply->abort();
    m_currentReply = m_nam.get(req);
    connect(m_currentReply, &QNetworkReply::downloadProgress, this, &UpdateService::onDownloadProgress);
    connect(m_currentReply, &QNetworkReply::finished, this, &UpdateService::onDownloadFinished);
}

void UpdateService::onDownloadProgress(qint64 received, qint64 total)
{
    m_downloaded = received;
    m_total = total;
    emit downloadProgressChanged();
}

void UpdateService::onDownloadFinished()
{
    if (!m_currentReply) return;
    QNetworkReply* reply = m_currentReply;
    m_currentReply = nullptr;

    const bool aborted = (reply->error() == QNetworkReply::OperationCanceledError);
    if (reply->error() != QNetworkReply::NoError) {
        reply->deleteLater();
        if (!aborted)
            setState(Failed, reply->errorString());
        else
            setState(UpdateAvailable);
        return;
    }

    QFile out(m_downloadedFile);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        reply->deleteLater();
        setState(Failed, QStringLiteral("Cannot write to %1").arg(m_downloadedFile));
        return;
    }
    out.write(reply->readAll());
    out.close();
    reply->deleteLater();

    setState(ReadyToInstall);
}

void UpdateService::cancel()
{
    if (m_currentReply) {
        m_currentReply->abort();
        // onDownloadFinished / onCheckFinished will run and reset state.
    } else {
        setState(Idle);
    }
}

void UpdateService::openReleasePage()
{
    if (!m_releaseUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_releaseUrl));
    }
}

void UpdateService::installAndRestart()
{
    if (m_state != ReadyToInstall) return;

#if defined(Q_OS_MACOS)
    // Mount the DMG via Finder; user drags the new app into Applications.
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_downloadedFile));
    QCoreApplication::quit();

#elif defined(Q_OS_WIN)
    // Launch the NSIS installer detached so it survives our exit.
    QProcess::startDetached(m_downloadedFile, {});
    QCoreApplication::quit();

#elif defined(Q_OS_LINUX)
    const QString currentAppImage = qEnvironmentVariable("APPIMAGE");
    if (currentAppImage.isEmpty()) {
        // Non-AppImage runtime — fall back to the release page.
        openReleasePage();
        return;
    }
    const QString backup = currentAppImage + ".bak";
    QFile::remove(backup);
    if (!QFile::rename(currentAppImage, backup)) {
        setState(Failed,
                 QStringLiteral("Cannot rename current AppImage. Check permissions on %1").arg(currentAppImage));
        return;
    }
    if (!QFile::rename(m_downloadedFile, currentAppImage)) {
        QFile::rename(backup, currentAppImage);   // restore
        setState(Failed, QStringLiteral("Cannot move downloaded AppImage into place."));
        return;
    }
    QFile newFile(currentAppImage);
    newFile.setPermissions(newFile.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup
                           | QFileDevice::ExeOther);
    QProcess::startDetached(currentAppImage, {});
    QCoreApplication::quit();
#endif
}

int UpdateService::compareVersions(const QString& a, const QString& b)
{
    auto parts = [](const QString& v) {
        QList<int> r;
        const auto chunks = v.split('.');
        for (const QString& c : chunks) r << c.toInt();
        while (r.size() < 3) r << 0;
        return r;
    };
    const auto pa = parts(a);
    const auto pb = parts(b);
    for (int i = 0; i < 3; ++i) {
        if (pa[i] < pb[i]) return -1;
        if (pa[i] > pb[i]) return 1;
    }
    return 0;
}

}   // namespace lv
