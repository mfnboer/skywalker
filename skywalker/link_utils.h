// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include <sky_tools/presence.h>
#include "enums.h"
#include "search_feed.h"
#include "wrapped_skywalker.h"
#include <atproto/lib/at_uri.h>

namespace Skywalker {

class LinkUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    QML_ELEMENT

public:
    static bool isFeedLink(const QString& link);
    static bool isListLink(const QString& link);
    static ATProto::ATUri isWebTileLink(const QString& link);
    Q_INVOKABLE static bool isDomain(const QString& value);
    Q_INVOKABLE static bool isWebLink(const QString& link);
    Q_INVOKABLE static bool hasScheme(const QString& link);
    Q_INVOKABLE static bool isValidDid(const QString& did);
    Q_INVOKABLE static bool isValidService(const QString& service); // atproto-proxy header value
    Q_INVOKABLE static QString getLinkWithScheme(const QString& link);
    Q_INVOKABLE static bool equalLinks(const QString& link1, const QString& link2);
    Q_INVOKABLE static QEnums::RefType getUriRefType(const QString& atUri);
    Q_INVOKABLE static QString getAuthorityFromUri(const QString& atUri);

    explicit LinkUtils(QObject* parent = nullptr);

    Q_INVOKABLE static QString toHttpsLink(const QString& atUri);
    Q_INVOKABLE static QString createSearchLink(const QString& searchText, const SearchOptions& searchOptions, const QString& meHandle);
    Q_INVOKABLE void openLink(const QString& link, const QString& containingText = {}, const QString& warning = {});
    Q_INVOKABLE bool openInAppBrowser(const QString& link, bool forceBrowser);

signals:
    void webLink(QString uri, QString containingText, bool hostInContainingText, QString warning, bool forceBrowser);
    void authorLink(QString handleOrDid);
    void searchLink(SearchFeed searchFeed);
    void postLink(QString atUri);
    void feedLink(QString atUri);
    void listLink(QString atUri);
    void starterPackLink(QString atUri);
    void webTileLink(QString atUri);

private:
    void openLink(const ATProto::ATUri& atUri, const std::function<void(const QString& uri)>& openFun);
    void openPostLink(const ATProto::ATUri& atUri);
    void openFeedLink(const ATProto::ATUri& atUri);
    void openListLink(const ATProto::ATUri& atUri);
    void openStarterPackLink(const ATProto::ATUri& atUri);
    void openWebTileLink(const ATProto::ATUri& atUri);
    static QString isAuthorLink(const QString& link);
    static SearchFeed isSearchLink(const QString& link);
    static ATProto::ATUri getPostUri(const QString& link);
    static ATProto::ATUri getFeedUri(const QString& link);
    static ATProto::ATUri getListUri(const QString& link);
    static ATProto::ATUri getStarterPackUri(const QString& link);
};

}
