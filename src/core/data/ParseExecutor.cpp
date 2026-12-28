#include "core/data/ParseExecutor.h"

#include <QPointer>
#include <QTimer>
#include <QtCore/qtcore-config.h>
#include <memory>
#if QT_CONFIG(thread) && QT_CONFIG(future)
#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#endif

namespace lv {

namespace {

#if QT_CONFIG(thread) && QT_CONFIG(future)
class ThreadedParseExecutor : public ParseExecutor
{
public:
    void parseLogs(QByteArray body, QObject* context, std::function<void(ParsedLogs)> done) override
    {
        auto promise = std::make_shared<QPromise<ParsedLogs>>();
        QFuture<ParsedLogs> future = promise->future();
        // The continuation is bound to `context`: it runs on its thread and is
        // dropped if `context` is gone by then.
        future.then(context, [done = std::move(done)](const ParsedLogs& parsed) { done(parsed); });
        QThreadPool::globalInstance()->start([promise, body = std::move(body)] {
            promise->start();
            promise->addResult(parseLogsResponse(body));
            promise->finish();
        });
    }

    void run(QObject* context, std::function<Apply()> work) override
    {
        auto promise = std::make_shared<QPromise<Apply>>();
        promise->future().then(context, [](const Apply& apply) {
            if (apply) apply();
        });
        QThreadPool::globalInstance()->start([promise, work = std::move(work)] {
            promise->start();
            promise->addResult(work());
            promise->finish();
        });
    }
};
#endif

class InlineParseExecutor : public ParseExecutor
{
public:
    void parseLogs(QByteArray body, QObject* context, std::function<void(ParsedLogs)> done) override
    {
        // Parsing, then taking the entries in, each in a turn of its own: on one
        // thread (the browser) the screen is drawn between them.
        QPointer<QObject> guard(context);
        QTimer::singleShot(0, context, [guard, body = std::move(body), done = std::move(done)]() mutable {
            auto parsed = std::make_shared<ParsedLogs>(parseLogsResponse(body));
            if (guard) QTimer::singleShot(0, guard.data(), [parsed, done = std::move(done)] { done(*parsed); });
        });
    }

    void run(QObject* context, std::function<Apply()> work) override
    {
        QTimer::singleShot(0, context, [work = std::move(work)] {
            if (const Apply apply = work()) apply();
        });
    }
};

}   // namespace

std::unique_ptr<ParseExecutor> makeThreadedParseExecutor()
{
#if QT_CONFIG(thread) && QT_CONFIG(future)
    return std::make_unique<ThreadedParseExecutor>();
#else
    return makeInlineParseExecutor();   // no threads in this Qt build
#endif
}

std::unique_ptr<ParseExecutor> makeInlineParseExecutor() { return std::make_unique<InlineParseExecutor>(); }

std::unique_ptr<ParseExecutor> makeDefaultParseExecutor() { return makeThreadedParseExecutor(); }

}   // namespace lv
