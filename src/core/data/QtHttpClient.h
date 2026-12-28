#pragma once

#include <QNetworkReply>

#include "core/data/Http.h"

class QNetworkAccessManager;

namespace lv {

// The transport failure a finished reply stands for; any HTTP status means the
// server answered, so 4xx/5xx are responses, not failures.
HttpResponse::Failure failureOf(QNetworkReply::NetworkError error, int httpStatus);

// HttpClient over QNetworkAccessManager (desktop, mobile and WebAssembly alike).
class QtHttpClient : public HttpClient
{
public:
    QtHttpClient();
    ~QtHttpClient() override;

    HttpCall* send(const HttpRequest& request) override;

private:
    QNetworkAccessManager* m_manager;
};

}   // namespace lv
