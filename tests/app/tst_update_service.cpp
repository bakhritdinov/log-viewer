// UpdateService against a local stand-in for GitHub: real sockets, no internet.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

#include "app/UpdateService.h"

using namespace lv;

namespace {

QByteArray repo() { return QByteArray(GITHUB_REPO); }

// GitHub's API and site: each answers with what the test sets.
class FakeGitHub : public QTcpServer
{
public:
    FakeGitHub()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onData(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        listen(QHostAddress::LocalHost);
    }

    QUrl base() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort())); }

    QByteArray apiStatus = "200 OK";
    QByteArray apiBody;
    QByteArray pageLocation;   // the redirect of …/releases/latest; empty: 404
    QList<QByteArray> paths;

private:
    void onData(QTcpSocket* s)
    {
        QByteArray& buf = m_buffers[s];
        buf += s->readAll();
        if (buf.indexOf("\r\n\r\n") < 0) return;
        const QByteArray path = buf.split(' ').value(1);
        paths << path;
        const QByteArray repo = ::repo();
        QByteArray head;
        QByteArray body;
        if (path == "/repos/" + repo + "/releases/latest") {
            head = "HTTP/1.1 " + apiStatus + "\r\nContent-Type: application/json\r\n";
            body = apiBody;
        } else if (path == "/" + repo + "/releases/latest" && !pageLocation.isEmpty()) {
            head = "HTTP/1.1 302 Found\r\nLocation: " + pageLocation + "\r\n";
        } else {
            head = "HTTP/1.1 404 Not Found\r\n";
        }
        s->write(head + "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        s->disconnectFromHost();
    }

    QHash<QTcpSocket*, QByteArray> m_buffers;
};

}   // namespace

class TestUpdateService : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("LogViewerTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_update_service"));
    }
    void init() { QSettings().clear(); }
    void cleanupTestCase() { QSettings().clear(); }

    // The API gives the release with its notes and the platform's asset.
    void fromTheApi()
    {
        FakeGitHub github;
        QJsonArray assets;
        for (const char* name :
             { "LogViewer-Windows-x64.exe", "LogViewer-macOS-Universal.dmg", "LogViewer-Linux.AppImage" })
            assets.append(QJsonObject{ { "name", name },
                                       { "browser_download_url", QStringLiteral("https://example/%1").arg(name) } });
        github.apiBody = QJsonDocument(QJsonObject{ { "tag_name", "v99.1.0" },
                                                    { "body", "Notes" },
                                                    { "html_url", "https://example/rel" },
                                                    { "assets", assets } })
                             .toJson();
        UpdateService updates;
        updates.setEndpoints(github.base(), github.base());
        updates.forceCheck();
        QTRY_COMPARE(updates.stateString(), QStringLiteral("available"));
        QCOMPARE(updates.latestVersion(), QStringLiteral("99.1.0"));
        QCOMPARE(updates.releaseNotes(), QStringLiteral("Notes"));
        QCOMPARE(github.paths.size(), 1);
    }

    // Reported: on Windows the check warned and found no new version. The API
    // refuses past 60 requests an hour per address (an office shares one):
    // the release page's redirect tells the version instead.
    void apiOverItsLimit()
    {
        FakeGitHub github;
        github.apiStatus = "403 rate limit exceeded";
        github.apiBody = QJsonDocument(QJsonObject{ { "message", "API rate limit exceeded" } }).toJson();
        github.pageLocation = github.base().toString().toUtf8() + "/" + repo() + "/releases/tag/v99.2.0";
        UpdateService updates;
        updates.setEndpoints(github.base(), github.base());
        updates.forceCheck();
        QTRY_COMPARE(updates.stateString(), QStringLiteral("available"));
        QCOMPARE(updates.latestVersion(), QStringLiteral("99.2.0"));
        QVERIFY(updates.releaseUrl().endsWith(QStringLiteral("/releases/tag/v99.2.0")));
        QVERIFY(updates.errorMessage().isEmpty());
    }

    // The same version as running: up to date, also from the page.
    void upToDateFromThePage()
    {
        FakeGitHub github;
        github.apiStatus = "429 Too Many Requests";
        github.pageLocation = "/" + repo() + "/releases/tag/v" + QByteArray(APP_VERSION);   // relative, as allowed
        UpdateService updates;
        updates.setEndpoints(github.base(), github.base());
        updates.forceCheck();
        QTRY_COMPARE(updates.stateString(), QStringLiteral("uptodate"));
    }

    // Neither answers: failed, with the API's reason.
    void bothFail()
    {
        FakeGitHub github;
        github.apiStatus = "503 Service Unavailable";
        UpdateService updates;
        updates.setEndpoints(github.base(), github.base());
        updates.forceCheck();
        QTRY_COMPARE(updates.stateString(), QStringLiteral("failed"));
        QVERIFY(!updates.errorMessage().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestUpdateService)
#include "tst_update_service.moc"
