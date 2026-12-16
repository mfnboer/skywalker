// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#pragma once
#include "songlink_links.h"
#include <sky_tools/web_service_base.h>
#include <QNetworkAccessManager>
#include <QObject>

namespace Skywalker {

class Songlink : public QObject, public WebServiceBase
{
    Q_OBJECT
    Q_PROPERTY(bool inProgress READ isInProgress NOTIFY inProgressChanged FINAL)
    QML_ELEMENT

public:
    explicit Songlink(QObject* parent = nullptr);

    Q_INVOKABLE static bool isMusicLink(const QString& link);
    Q_INVOKABLE static bool isCached(const QString& link);
    Q_INVOKABLE void getLinks(const QString& musicLink);
    bool isInProgress() const { return mInProgress; }

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void linksFound(SonglinkLinks);
    void failure(QString error);
    void inProgressChanged();

private:
    virtual QUrl buildUrl(const QString& endpoint, const Params& params) const override;
    void init();
    void setInProgress(bool inProgress);
    void processGetLinksReply(QNetworkReply* reply, const QString& musicLink);

    bool mInProgress = false;
    const QString mApiKey;
    QString mCountryCode;
};

}
