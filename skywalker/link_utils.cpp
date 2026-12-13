// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "link_utils.h"
#include "at_regex.h"
#include "share_utils.h"
#include "skywalker.h"
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <atproto/lib/at_regex.h>
#include <atproto/lib/tlds.h>
#include <QRegularExpression>

namespace Skywalker {

bool LinkUtils::isFeedLink(const QString& link)
{
    const ATProto::ATUri uri = getFeedUri(link);
    return uri.isValid();
}

bool LinkUtils::isListLink(const QString& link)
{
    const ATProto::ATUri uri = getListUri(link);
    return uri.isValid();
}

bool LinkUtils::isDomain(const QString& value)
{
    const auto index = value.lastIndexOf('.');

    if (index < 0)
        return false;

    const auto& lastPart = value.sliced(index + 1);

    if (!ATProto::isValidTLD(lastPart))
        return false;

    if (index == 0)
        return true;

    auto match = !value.startsWith('.') ? ATProto::ATRegex::DOMAIN.match(value) : ATProto::ATRegex::HANDLE.match(value.sliced(1));
    return match.hasMatch();
}

LinkUtils::LinkUtils(QObject* parent) :
    WrappedSkywalker(parent)
{
}

bool LinkUtils::isWebLink(const QString& link)
{
    if (link.contains(' '))
        return false;

    const QUrl url(link);
    return url.isValid() && isDomain(url.host()) && (url.scheme() == "https" || url.scheme() == "http");
}

bool LinkUtils::hasScheme(const QString& link)
{
    const QUrl url(link);
    return !url.scheme().isEmpty();
}

bool LinkUtils::isValidDid(const QString& did)
{
    return ATProto::ATRegex::isValidDid(did);
}

bool LinkUtils::isValidService(const QString& service)
{
    return ATProto::ATRegex::isValidAtprotoProxy(service);
}

QString LinkUtils::getLinkWithScheme(const QString& link)
{
    const QString value = link.trimmed();

    if (value.isEmpty() || hasScheme(value))
        return value;

    return "https://" + value;
}

bool LinkUtils::equalLinks(const QString& link1, const QString& link2)
{
    const QString lhs = link1.endsWith('/') ? link1.chopped(1) : link1;
    const QString rhs = link2.endsWith('/') ? link2.chopped(1) : link2;
    return lhs == rhs;
}

QEnums::RefType LinkUtils::getUriRefType(const QString& atUri)
{
    const ATProto::ATUri uri(atUri);

    if (!uri.isValid())
        return QEnums::REF_TYPE_UNKNOWN;

    const QString& collection = uri.getCollection();

    if (collection == ATProto::ATUri::COLLECTION_FEED_POST)
        return QEnums::REF_TYPE_POST;
    if (collection == ATProto::ATUri::COLLECTION_FEED_GENERATOR)
        return QEnums::REF_TYPE_FEED;
    if (collection == ATProto::ATUri::COLLECTION_GRAPH_LIST)
        return QEnums::REF_TYPE_LIST;
    if (collection == ATProto::ATUri::COLLECTION_GRAPH_STARTERPACK)
        return QEnums::REF_TYPE_STARTER_PACK;
    if (collection == ATProto::ATUri::COLLECTION_ACTOR_STATUS)
        return QEnums::REF_TYPE_ACTOR_STATUS;
    if (collection == ATProto::ATUri::COLLECTION_ACTOR_LINK)
        return QEnums::REF_TYPE_ACTOR_LINK;

    qWarning() << "Unknown ref:" << atUri;
    return QEnums::REF_TYPE_UNKNOWN;
}

QString LinkUtils::getAuthorityFromUri(const QString& atUri)
{
    const ATProto::ATUri uri(atUri);
    return uri.isValid() ? uri.getAuthority() : "";
}

QString LinkUtils::toHttpsLink(const QString& atUri)
{
    ATProto::ATUri uri(atUri);

    if (!uri.isValid())
        return {};

    QString httpsLink = uri.toHttpsUri();

    if (httpsLink.isEmpty())
    {
        if (uri.getCollection() == ATProto::IngDaslMasl::Masl::TYPE)
            httpsLink = QString("https://mu.social/%1/app/%2").arg(uri.getAuthority(), uri.getRkey());
        else
            qWarning() << "Unknown uri type:" << atUri;
    }

    return httpsLink;
}

QString LinkUtils::createSearchLink(const QString& searchText, const SearchOptions& searchOptions, const QString& meHandle)
{
    qDebug() << "Create search link:" << searchText << "options:" << searchOptions.getDescription();
    QUrlQuery query = searchOptions.toUrlQuery(searchText, meHandle);
    QUrl url("https://bsky.app/search");
    url.setQuery(query);
    qDebug() << url;
    return url.toString();
}

// HACK: mu.social webtiles use a post-like link in an external embed, e.g.
// https://tiles.mu.social/profile/sherif.mu.social/post/3n3mk6dkhis2k
// By its structure it would be intercepted as a link to a post:
// at://sherif.mu.social/app.bsky.feed.post/3n3mk6dkhis2k
// Note that the host is tiles.mu.social, not mu.social. We do not want to
// intercept these.
static bool neverIntercept(const QString& link)
{
    QUrl url(link);
    return url.host() == "tiles.mu.social";
}

void LinkUtils::openLink(const QString& link, const QString& containingText, const QString& warning)
{
    qDebug() << "LinkUtils is opening: " << link << " with text " << containingText << "warning:" << warning;
    const bool forceBrowser = neverIntercept(link);

    if (!forceBrowser)
    {
        const auto atUri = getPostUri(link);

        if (atUri.isValid())
        {
            openPostLink(atUri);
            return;
        }

        const auto feedAtUri = getFeedUri(link);

        if (feedAtUri.isValid())
        {
            openFeedLink(feedAtUri);
            return;
        }

        const auto listAtUri = getListUri(link);

        if (listAtUri.isValid())
        {
            openListLink(listAtUri);
            return;
        }

        const auto starterPackAtUri = getStarterPackUri(link);

        if (starterPackAtUri.isValid())
        {
            openStarterPackLink(starterPackAtUri);
            return;
        }

        const auto handleOrDid = isAuthorLink(link);

        if (!handleOrDid.isEmpty())
        {
            emit authorLink(handleOrDid);
            return;
        }

        const SearchFeed searchFeed = isSearchLink(link);

        if (!searchFeed.isNull())
        {
            emit searchLink(searchFeed);
            return;
        }

        const auto tileAtUri = isWebTileLink(link);

        if (tileAtUri.isValid())
        {
            openWebTileLink(tileAtUri);
            return;
        }
    }

    const QUrl url(link);
    QString host = url.host();

    if (host.startsWith("www."))
        host = host.slice(4);

    bool hostPresent = url.isValid() && containingText.contains(host, Qt::CaseInsensitive);
    qDebug() << "LinkUtils is emitting webLink with hostPresent: " << hostPresent;
    emit webLink(link, containingText, hostPresent, warning, forceBrowser);
}

bool LinkUtils::openInAppBrowser(const QString& link, bool forceBrowser)
{
    Q_ASSERT(mSkywalker);
    ShareUtils* shareUtils = mSkywalker->getShareUtils();
    return shareUtils->openLinkInApp(link, forceBrowser);
}

void LinkUtils::openLink(const ATProto::ATUri& atUri, const std::function<void(const QString& uri)>& openFun)
{
    if (!atUri.authorityIsHandle())
    {
        openFun(atUri.toString());
        return;
    }

    bskyClient()->resolveHandle(atUri.getAuthority(),
        [presence=getPresence(), atUri, openFun](auto output){
            if (!presence)
                return;

            auto postAtUri = atUri;
            postAtUri.setAuthority(output->mDid);
            postAtUri.setAuthorityIsHandle(false);
            openFun(postAtUri.toString());
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void LinkUtils::openPostLink(const ATProto::ATUri& atUri)
{
    openLink(atUri, [this](const QString& uri){ emit postLink(uri); });
}

void LinkUtils::openFeedLink(const ATProto::ATUri& atUri)
{
    openLink(atUri, [this](const QString& uri){ emit feedLink(uri); });
}

void LinkUtils::openListLink(const ATProto::ATUri& atUri)
{
    openLink(atUri, [this](const QString& uri){ emit listLink(uri); });
}

void LinkUtils::openStarterPackLink(const ATProto::ATUri& atUri)
{
    openLink(atUri, [this](const QString& uri){ emit starterPackLink(uri); });
}

void LinkUtils::openWebTileLink(const ATProto::ATUri& atUri)
{
    openLink(atUri, [this](const QString& atUri){ emit webTileLink(atUri); });
}

static bool isWebAppDomain(const QString& domain)
{
    static const std::unordered_set<QString> WEB_APP_DOMAINS = {
        "bsky.app",
        "mu.social",
        "blacksky.community",
        "northsky.app"
    };

    return WEB_APP_DOMAINS.contains(domain);
}

QString LinkUtils::isAuthorLink(const QString& link)
{
    static const QRegularExpression authorHandleRE(
            QString(R"(^https:\/\/(?<domain>%1)\/profile\/(?<handle>%2)\/?$)").arg(
                ATProto::ATRegex::DOMAIN.pattern(), // e.g. bksy.app or mu.social
                ATProto::ATRegex::HANDLE.pattern()));
    static const QRegularExpression authorDidRE(
            QString(R"(^https:\/\/(?<domain>%1)\/profile\/(?<did>%2)\/?$)").arg(
                ATProto::ATRegex::DOMAIN.pattern(), // e.g. bksy.app or mu.social
                ATProto::ATRegex::DID.pattern()));

    auto match = authorHandleRE.match(link);

    if (match.hasMatch() && isWebAppDomain(match.captured("domain")))
        return match.captured("handle");

    match = authorDidRE.match(link);

    if (match.hasMatch() && isWebAppDomain(match.captured("domain")))
        return match.captured("did");

    return {};
}

SearchFeed LinkUtils::isSearchLink(const QString& link)
{
    static const QRegularExpression searchRE(
            QString(R"(^https:\/\/(?<domain>%1)\/search\?.*$)").arg(
                ATProto::ATRegex::DOMAIN.pattern()));

    auto match = searchRE.match(link);

    if (!match.hasMatch() || !isWebAppDomain(match.captured("domain")))
        return {};

    const QUrl url(link);

    if (!url.isValid())
    {
        qWarning() << "Invalid link:" << link;
        return {};
    }

    const QString queryString = url.query();

    if (queryString.isEmpty())
    {
        qWarning() << "Missing query:" << link;
        return {};
    }

    const QUrlQuery query(queryString);
    const auto [q, options] = SearchOptions::fromUrlQuery(query);

    if (q.isEmpty())
    {
        qWarning() << "q-param missing:" << link;
        return {};
    }

    return SearchFeed(q, options);
}

ATProto::ATUri LinkUtils::isWebTileLink(const QString& link)
{
    static const QRegularExpression tileHandleRE(
        QString(R"(^https:\/\/mu.social\/(?<handle>%1)\/app\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::HANDLE.pattern(),
            ATProto::ATRegex::RKEY.pattern()));
    static const QRegularExpression tileDidRE(
        QString(R"(^https:\/\/mu.social\/(?<did>%1)\/app\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::DID.pattern(),
            ATProto::ATRegex::RKEY.pattern()));

    auto match = tileHandleRE.match(link);

    if (match.hasMatch())
    {
        ATProto::ATUri atUri{match.captured("handle"), ATProto::IngDaslMasl::Masl::TYPE, match.captured("rkey")};
        atUri.setAuthorityIsHandle(true);
        return atUri;
    }

    match = tileDidRE.match(link);

    if (match.hasMatch())
        return ATProto::ATUri{match.captured("did"), ATProto::IngDaslMasl::Masl::TYPE, match.captured("rkey")};

    return {};
}

ATProto::ATUri LinkUtils::getPostUri(const QString& link)
{
    const auto atUri = ATProto::ATUri::fromHttpsPostUri(link);
    if (atUri.isValid())
        return atUri;

    return {};
}

ATProto::ATUri LinkUtils::getFeedUri(const QString& link)
{
    const auto atUri = ATProto::ATUri::fromHttpsFeedUri(link);
    if (atUri.isValid())
        return atUri;

    return {};
}

ATProto::ATUri LinkUtils::getListUri(const QString& link)
{
    const auto atUri = ATProto::ATUri::fromHttpsListUri(link);
    if (atUri.isValid())
        return atUri;

    return {};
}

ATProto::ATUri LinkUtils::getStarterPackUri(const QString& link)
{
    const auto atUri = ATProto::ATUri::fromHttpsStarterPackUri(link);
    if (atUri.isValid())
        return atUri;

    return {};
}

}
