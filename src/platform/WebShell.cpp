#include "WebShell.h"

#include <QGuiApplication>
#include <QInputMethodQueryEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include "app/LiveSession.h"
#include "app/Session.h"

#ifdef Q_OS_WASM
#include "app/DeviceBridge.h"
#include "app/LogListModel.h"
#include <QHash>
#include <QMetaObject>
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <functional>
#endif

namespace lv::webshell {

#ifdef Q_OS_WASM

namespace {

Session* g_session = nullptr;

QString pageAddress() { return QString::fromStdString(emscripten::val::global("location")["href"].as<std::string>()); }

// A function the page defines (index.html), called if it is there.
void callPage(const char* name, const emscripten::val& arg = emscripten::val::undefined())
{
    const emscripten::val fn = emscripten::val::global(name);
    if (fn.typeOf().as<std::string>() == "function") fn(arg);
}

// From the page: the network is back — repeat what failed.
void onOnline()
{
    if (g_session && g_session->hasError())
        QMetaObject::invokeMethod(g_session, [] { g_session->retry(); }, Qt::QueuedConnection);
}

// From the page: the text of the file the user picked (after logviewerOpenFile).
void onFileOpened(std::string content)
{
    if (!g_session) return;
    const QString text = QString::fromStdString(content);
    QMetaObject::invokeMethod(g_session, [text] { g_session->device()->deliverFile(text); }, Qt::QueuedConnection);
}

// Reachability probes waiting for the page's answer, by id.
QHash<int, std::function<void(bool)>> g_probes;
int g_nextProbe = 0;

// From the page: whether the probed server answered (logviewerProbe).
void onProbeResult(int id, bool reachable)
{
    QMetaObject::invokeMethod(
        qApp,
        [id, reachable] {
            if (auto done = g_probes.take(id)) done(reachable);
        },
        Qt::QueuedConnection);
}

bool pageHas(const char* name) { return emscripten::val::global(name).typeOf().as<std::string>() == "function"; }

// From the page: what the phone's browser gives the focused field and Qt in
// the browser misses (index.html): pasted text and ⌫.
void onInsertText(std::string text)
{
    if (!g_session) return;
    const QString t = QString::fromStdString(text);
    QMetaObject::invokeMethod(g_session, [t] { g_session->device()->insertText(t); }, Qt::QueuedConnection);
}

void onDeleteBackward(bool word)
{
    if (!g_session) return;
    QMetaObject::invokeMethod(g_session, [word] { g_session->device()->deleteBackward(word); }, Qt::QueuedConnection);
}

void onSelect(int anchor, int cursor)
{
    if (!g_session) return;
    QMetaObject::invokeMethod(
        g_session, [anchor, cursor] { g_session->device()->select(anchor, cursor); }, Qt::QueuedConnection);
}

// The field being edited, for the page (logviewerField): the browser's own
// input lies over it, so touches on it are the browser's (its native edit
// menu: Paste, Select) and its text and selection follow the field's. Null:
// no field.
QString g_lastField;
void reportField()
{
    QObject* focus = QGuiApplication::focusObject();
    auto* item = qobject_cast<QQuickItem*>(focus);
    emscripten::val field = emscripten::val::null();
    QString key;
    if (item && item->isVisible() && item->window()) {
        QInputMethodQueryEvent query(Qt::ImEnabled | Qt::ImSurroundingText | Qt::ImCursorPosition | Qt::ImAnchorPosition
                                     | Qt::ImHints);
        QCoreApplication::sendEvent(item, &query);
        if (query.value(Qt::ImEnabled).toBool()) {
            const QRectF r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            const QString text = query.value(Qt::ImSurroundingText).toString();
            const int cursor = query.value(Qt::ImCursorPosition).toInt();
            const int anchor = query.value(Qt::ImAnchorPosition).toInt();
            const bool hidden = Qt::InputMethodHints(query.value(Qt::ImHints).toInt()).testFlag(Qt::ImhHiddenText);
            key = QStringLiteral("%1,%2,%3,%4|%5|%6|%7|%8")
                      .arg(r.x())
                      .arg(r.y())
                      .arg(r.width())
                      .arg(r.height())
                      .arg(text)
                      .arg(cursor)
                      .arg(anchor)
                      .arg(hidden);
            if (key != g_lastField) {
                field = emscripten::val::object();
                field.set("x", r.x());
                field.set("y", r.y());
                field.set("w", r.width());
                field.set("h", r.height());
                field.set("text", text.toStdString());
                field.set("cursor", cursor);
                field.set("anchor", anchor);
                field.set("hidden", hidden);
            }
        }
    }
    if (key == g_lastField) return;
    g_lastField = key;
    callPage("logviewerField", field);
}

// From the page: another share link was opened (the address after # changed).
void onOpenLink(std::string url)
{
    if (!g_session) return;
    const QString link = QString::fromStdString(url);
    QMetaObject::invokeMethod(g_session, [link] { g_session->openLink(link); }, Qt::QueuedConnection);
}

}   // namespace

void attach(QQuickWindow* window, Session& session)
{
    g_session = &session;
    // Links point at this page: its address without the part after #.
    QString base = pageAddress();
    if (const qsizetype hash = base.indexOf(u'#'); hash >= 0) base.truncate(hash);
    session.setShareBaseUrl(base);

    // The browser bar and the page behind the app follow its theme (the bar
    // colour of the dark and light designs).
    if (window) {
        const auto paint = [window] {
            const bool dark = window->color().lightness() < 128;
            callPage("logviewerThemeColor", emscripten::val(dark ? "#161b22" : "#f6f8fa"));
        };
        QObject::connect(window, &QQuickWindow::colorChanged, window, paint);
        paint();
    }

    // CORS or no connection: the page sends a request it may not read; an
    // answer means the server is there and CORS hid it.
    if (pageHas("logviewerProbe")) {
        session.services().setReachabilityProbe([](const QUrl& url, std::function<void(bool)> done) {
            const int id = ++g_nextProbe;
            g_probes.insert(id, std::move(done));
            emscripten::val probe = emscripten::val::object();
            probe.set("id", id);
            probe.set("url", url.toString().toStdString());
            callPage("logviewerProbe", probe);
        });
    }

    // The system share sheet where the browser has one (phones), and files the
    // user saves or picks through the page.
    DeviceBridge* device = session.device();
    if (!emscripten::val::global("navigator")["share"].isUndefined()) {
        device->setShareHandler([](const QString& title, const QString& url) {
            emscripten::val data = emscripten::val::object();
            data.set("title", title.toStdString());
            data.set("url", url.toStdString());
            callPage("logviewerShare", data);
        });
    }
    if (pageHas("logviewerSaveFile") && pageHas("logviewerOpenFile")) {
        device->setFileHandlers(
            [](const QString& name, const QString& content) {
                emscripten::val file = emscripten::val::object();
                file.set("name", name.toStdString());
                file.set("content", content.toStdString());
                callPage("logviewerSaveFile", file);
            },
            [] { callPage("logviewerOpenFile"); });
    }

    // The browser's edit menu on the field being edited: the field, each frame
    // it changes (it scrolls, the text and selection change).
    if (window && pageHas("logviewerField")) {
        device->setSystemEditMenu(true);
        QObject::connect(window, &QQuickWindow::afterAnimating, window, reportField);
        QObject::connect(qApp, &QGuiApplication::focusObjectChanged, window, reportField);
    }

    // The screen stays on while live tail runs (the page holds a wake lock).
    QObject::connect(session.live(), &LiveSession::runningChanged, &session,
                     [&session] { callPage("logviewerKeepAwake", emscripten::val(session.live()->isRunning())); });

    // The phone's keyboard only for a text field: the page keeps it closed
    // otherwise (Qt focuses its hidden input on touches; iOS then opened the
    // keyboard on every swipe).
    const auto reportEditing = [] {
        QObject* focus = QGuiApplication::focusObject();
        bool editing = false;
        if (focus) {
            QInputMethodQueryEvent query(Qt::ImEnabled);
            QCoreApplication::sendEvent(focus, &query);
            const auto* item = qobject_cast<QQuickItem*>(focus);
            editing = query.value(Qt::ImEnabled).toBool() && (!item || item->isVisible());
        }
        callPage("logviewerEditing", emscripten::val(editing));
    };
    QObject::connect(qApp, &QGuiApplication::focusObjectChanged, &session, reportEditing);
    reportEditing();

    // Successful searches: the page offers installing after the second one.
    QObject::connect(&session, &Session::loadingChanged, &session, [&session] {
        if (!session.isLoading() && !session.hasError() && session.logs()->totalCount() > 0)
            callPage("logviewerSearchSucceeded");
    });
}

bool openInitialLink(Session& session)
{
    const QString address = pageAddress();
    return address.contains(QStringLiteral("#/open?")) && session.openLink(address);
}

EMSCRIPTEN_BINDINGS(logviewer_webshell)
{
    emscripten::function("logviewerOnline", &onOnline);
    emscripten::function("logviewerOpenLink", &onOpenLink);
    emscripten::function("logviewerFileOpened", &onFileOpened);
    emscripten::function("logviewerProbeResult", &onProbeResult);
    emscripten::function("logviewerInsertText", &onInsertText);
    emscripten::function("logviewerDeleteBackward", &onDeleteBackward);
    emscripten::function("logviewerSelect", &onSelect);
}

#else

void attach(QQuickWindow*, Session&) {}
bool openInitialLink(Session&) { return false; }

#endif

}   // namespace lv::webshell
