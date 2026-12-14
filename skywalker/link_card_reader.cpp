// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "link_card_reader.h"
#include "chat.h"
#include "definitions.h"
#include "html_utils.h"
#include "link_utils.h"
#include "skywalker.h"
#include "unicode_fonts.h"
#include <sky_tools/app_definitions.h>
#include <QRegularExpression>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QUrlQuery>

namespace Skywalker {

using namespace std::chrono_literals;

// Store cookies for this session only. No permanent storage!
class CookieJar : public QNetworkCookieJar
{
public:
    QList<QNetworkCookie> cookiesForUrl(const QUrl& url) const override
    {
        qDebug() << "Get cookies for:" << url;
        const auto cookies = QNetworkCookieJar::cookiesForUrl(url);

        for (const auto& cookie : cookies)
            qDebug() << "Cookie name:" << QString(cookie.name()) << "value:" << QString(cookie.value());

        return cookies;
    }

    bool setCookiesFromUrl(const QList<QNetworkCookie>& cookieList, const QUrl& url) override
    {
        qDebug() << "Set cookies from:" << url;

        for (const auto& cookie : cookieList)
            qDebug() << "Cookie:" << cookie.name() << "=" << cookie.value() << "domain:" << cookie.domain() << "path:" << cookie.path();

        bool retval = QNetworkCookieJar::setCookiesFromUrl(cookieList, url);
        qDebug() << "Cookies accepted:" << retval;
        return retval;
    }

    bool setCookiesFromReply(const QNetworkReply& reply)
    {
        const QVariant setCookie = reply.header(QNetworkRequest::SetCookieHeader);
        if (setCookie.isValid())
        {
            const auto cookies = setCookie.value<QList<QNetworkCookie>>();
            return setCookiesFromUrl(cookies, reply.url());
        }

        return false;
    }
};

// NOTE: we cannot use the NetworkAccessManager from NetworkHolder.
// We need an isolated NAM to handle the cookies.
LinkCardReader::LinkCardReader(QObject* parent):
    WrappedSkywalker(parent),
    mNetwork(new QNetworkAccessManager(this)),
    mCardCache(100),
    mGifUtils(this)
{
    mNetwork->setAutoDeleteReplies(true);
    mNetwork->setAutoDeleteReplies(10000);

    QLocale locale;
    mAcceptLanguage = QString("%1_%2, *;q=0.5").arg(
        QLocale::languageToCode(locale.language()),
        QLocale::territoryToCode(locale.territory()));
    qDebug() << "Accept-Language:" << mAcceptLanguage;
}

LinkCard* LinkCardReader::makeLinkCard(const QString& link, const QString& title,
                       const QString& description, const QString& thumb)
{
    LinkCard* card = new LinkCard(this);
    card->setLink(link);
    card->setTitle(title);
    card->setDescription(description);
    card->setThumb(thumb);

    QUrl url(link);
    mCardCache.insert(url, card);
    return mCardCache[url];
}

static QUrl cleanLink(const QString& link)
{
    QString cleanedLink = link.startsWith("http") ? link : "https://" + link;

    // 2026-11-06 I don't know why I stripped the trailing / off.
    // It caused an error with: https://ryancheley.com/2026/08/17/what-if-maintainer-burnout-isn-t-burnout/
    // Stripping off the / causes an erroneuous redirect to http (instead of https). That is a
    // server error. But still why would we strip off the /
    // if (cleanedLink.endsWith("/"))
    //     cleanedLink = cleanedLink.sliced(0, cleanedLink.size() - 1);

    return QUrl(cleanedLink);
}

void LinkCardReader::setInProgress(QNetworkReply* reply)
{
    if (mInProgress != reply)
    {
        mInProgress = reply;
        emit inProgressChanged();
    }
}

QNetworkReply* LinkCardReader::sendRequest(const QUrl& url, bool retry, bool cookieSaveControl)
{
    QNetworkRequest request(url);

    // Without cookieSaveControl YouTube Shorts does not load
    // With cookieSaveControl www.noordhollandsdagblad.nl fails
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, cookieSaveControl);

    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setRawHeader("Accept", "*/*");
    request.setRawHeader("Accept-Encoding", "identity");
    request.setRawHeader("Accept-Language", mAcceptLanguage.toUtf8()); // For Reuters
    request.setRawHeader("Priority", "i"); // For Reuters


    if (url.host().endsWith("nytimes.com"))
        request.setRawHeader("User-Agent", AppDefinitions::getUserAgentString("Bluesky").toUtf8());
    else
        request.setRawHeader("User-Agent", AppDefinitions::getUserAgentString().toUtf8()); // For Reuters, WSJ

    // NOTE: WSJ requires a User-Agent with comment: Skywalker/version (android)
    //       When (android) is replaced by (ubuntu) it does not work??
    //       For Reuters this is sufficient: Skywalker/version
    //       29-10-2026: NYT only works when Bluesky is in the User-Agent: Skywalker/version (Bluesky)

    QNetworkReply* reply = mNetwork->get(request);
    setInProgress(reply);
    mPrevDestination = url;
    mRetry = retry;
    mCookieSaveControl = cookieSaveControl;

    return reply;
}

void LinkCardReader::getLinkCard(const QString& link, bool retry, bool cookieSaveControl)
{
    qDebug() << "Get link card:" << link << "retry:" << retry << "cookieSaveControl:" << cookieSaveControl;

    if (mInProgress)
    {
        mInProgress->abort();
        setInProgress(nullptr);
    }

    QUrl url = cleanLink(link);

    if (!url.isValid())
    {
        qWarning() << "Invalid link:" << link;
        emit linkCardFailed();
        return;
    }

    auto* card = mCardCache[url];
    if (card)
    {
        qDebug() << "Got card from cache:" << card->getLink();

        if (!card->isEmpty())
        {
            emit linkCard(card);
        }
        else
        {
            qDebug() << "Card is empty";
            emit linkCardFailed();
        }

        return;
    }

    const QString urlString = url.toString();

    if (Chat::isJoinLinkUri(urlString))
    {
        qDebug() << "Chat join link:" << link;
        getJoinRequestLinkCard(url);
        return;
    }

    if (mGifUtils.isGiphyLink(urlString))
    {
        qDebug() << "Giphy URL:" << url;
        const QString gifUrl = mGifUtils.getGifUrl(urlString);

        if (!gifUrl.isNull())
        {
            qDebug() << "Create Giphy link card";

            TenorGif gif("",
                         tr("This GIF has been posted from Skywalker for Android. Get Skywalker from Google Play.<br>Bluesky: @%1").arg(SKYWALKER_HANDLE),
                         "",
                         gifUrl, QSize{},
                         gifUrl, QSize{},
                         gifUrl, QSize{});

            emit linkGif(gif);
            return;
        }
    }

    const ATProto::ATUri tileAtUri = LinkUtils::isWebTileLink(urlString);

    if (tileAtUri.isValid())
    {
        qDebug() << "Web tile link:" << link;
        getWebTileLinkCard(url, tileAtUri);
        return;
    }

    if (!retry)
    {
        qDebug() << "Reset cookie jar";
        mNetwork->setCookieJar(new CookieJar);
    }

    QNetworkReply* reply = sendRequest(url, retry, cookieSaveControl);

    connect(reply, &QNetworkReply::finished, this, [this, reply]{ extractLinkCard(reply); });
    connect(reply, &QNetworkReply::errorOccurred, this, [this, reply](auto errCode){ linkCardRequestFailed(reply, errCode); });
    connect(reply, &QNetworkReply::sslErrors, this, [this, reply]{ linkCardRequestSslFailed(reply); });
    connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl& url){ redirect(reply, url); });
}

static QString matchRegexes(const std::vector<QRegularExpression>& regexes, const QByteArray& data, const QString& group)
{
    for (const auto& re : regexes)
    {
        auto match = re.match(data);

        if (match.hasMatch())
            return match.captured(group);
    }

    return {};
}

static const std::vector<QRegularExpression>& getOgTitleREs()
{
    const QString ogTitleStr1(R"(<meta [^>]*(property|name) *=[\"']?(og:|twitter:)?title[\"']? [^>]*content=%1(?<title>[^%1]+?)%1[^>]*>)");
    const QString ogTitleStr2(R"(<meta [^>]*content=%1(?<title>[^%1]+?)%1 [^>]*(property|name)=[\"']?(og:|twitter:)?title[\"']?[^>]*>)");

    static const std::vector<QRegularExpression> ogTitleREs = {
        QRegularExpression(ogTitleStr1.arg('"')),
        QRegularExpression(ogTitleStr1.arg('\'')),
        QRegularExpression(ogTitleStr2.arg('"')),
        QRegularExpression(ogTitleStr2.arg('\''))
    };

    return ogTitleREs;
}

static const std::vector<QRegularExpression>& getHtmlTitleREs()
{
    const QString htmlTitleStr(R"(<title[^>]*>(?<title>[^<]+)</title>)");

    static const std::vector<QRegularExpression> htmlTitleREs = {
        QRegularExpression(htmlTitleStr)
    };

    return htmlTitleREs;
}

bool LinkCardReader::retryHack(const QUrl& requestUrl, const QString& title, const GetFun& getFun)
{
    // HACK: for some reason Twitch does not give the linkcard for a channel on the first call
    // NOTE: that a delay (500ms) is needed. Immediate retry does not work.
    if (!mRetry && requestUrl.host().endsWith("twitch.tv") && title.toLower() == "twitch")
    {
        qDebug() << "Retry Twitch:" << requestUrl.toString();
        QTimer::singleShot(500ms, this, [this, requestUrl, getFun]{ getFun(requestUrl.toString(), true, mCookieSaveControl); });
        return true;
    }

    return false;
}

bool LinkCardReader::retryCookie(QNetworkReply* reply, const GetFun& getFun)
{
    auto* cookieJar = static_cast<CookieJar*>(mNetwork->cookieJar());
    Q_ASSERT(cookieJar);

    if (!mRetry && cookieJar->setCookiesFromReply(*reply))
    {
        qDebug() << "Cookies stored, retry";
        getFun(reply->request().url().toString(), true, mCookieSaveControl);
        return true;
    }
    else if (!mCookieSaveControl)
    {
        qDebug() << "Retry with cookie save control on";
        getFun(reply->request().url().toString(), false, true);
        return true;
    }

    return false;
}

void LinkCardReader::extractLinkCard(QNetworkReply* reply)
{
    static const std::vector<QRegularExpression>& ogTitleREs = getOgTitleREs();
    static const std::vector<QRegularExpression>& htmlTitleREs = getHtmlTitleREs();

    // First try to find a qualified description og:description or twitter:description
    // When that if no found just try description
    static const QString ogDescriptionStr1(R"(<meta [^>]*(property|name) *=[\"']?(og:|twitter:)description[\"']? [^>]*content=%1(?<description>[^%1]+?)%1[^>]*>)");
    static const QString ogDescriptionStr2(R"(<meta [^>]*content=%1(?<description>[^%1]+?)%1 [^>]*(property|name)=[\"']?(og:|twitter:)description[\"']?[^>]*>)");
    static const QString ogDescriptionStr3(R"(<meta [^>]*(property|name) *=[\"']?description[\"']? [^>]*content=%1(?<description>[^%1]+?)%1[^>]*>)");
    static const QString ogDescriptionStr4(R"(<meta [^>]*content=%1(?<description>[^%1]+?)%1 [^>]*(property|name)=[\"']?description[\"']?[^>]*>)");

    static const std::vector<QRegularExpression> ogDescriptionREs = {
        QRegularExpression(ogDescriptionStr1.arg('"')),
        QRegularExpression(ogDescriptionStr1.arg('\'')),
        QRegularExpression(ogDescriptionStr2.arg('"')),
        QRegularExpression(ogDescriptionStr2.arg('\'')),
        QRegularExpression(ogDescriptionStr3.arg('"')),
        QRegularExpression(ogDescriptionStr3.arg('\'')),
        QRegularExpression(ogDescriptionStr4.arg('"')),
        QRegularExpression(ogDescriptionStr4.arg('\''))
    };

    static const QString ogImageStr1(R"(<meta [^>]*(property|name) *=[\"']?(og:|twitter:)?image(?!:)[\"']? [^>]*content=%1(?<image>[^%1]+?)%1[^>]*>)");
    static const QString ogImageStr2(R"(<meta [^>]*content=%1(?<image>[^%1]+?)%1 [^>]*(property|name)=[\"']?(og:|twitter:)?image(?!:)[\"']?[^>]*>)");
    static const QString ogImageStr3(R"(<meta [^>]*(property|name) *=[\"']?(og:|twitter:)?image(?!:)[\"']? [^>]*content=(?<image>[^ \"]+?)[^>]*>)");
    static const QString ogImageStr4(R"(<meta [^>]*content=(?<image>[^ \"]+?) [^<]*(property|name)=[\"']?(og:|twitter:)?image(?!:)[\"']?[^>]*>)");

    static const std::vector<QRegularExpression> ogImageREs = {
        QRegularExpression(ogImageStr1.arg('"')),
        QRegularExpression(ogImageStr1.arg('\'')),
        QRegularExpression(ogImageStr2.arg('"')),
        QRegularExpression(ogImageStr2.arg('\'')),
        QRegularExpression(ogImageStr3),
        QRegularExpression(ogImageStr4)
    };

    static const QString linkStandardSiteDocument(R"(<link [^>]*rel *= *[\"']site\.standard\.document[\"'] [^>]*href *= *%1(?<link>[^%1]+?)%1[^>]*>)");

    static const std::vector<QRegularExpression> linkStandardSiteDocumentREs = {
        QRegularExpression(linkStandardSiteDocument.arg('"')),
        QRegularExpression(linkStandardSiteDocument.arg('\''))
    };

    static const QString linkStandardSitePublication(R"(<link [^>]*rel *= *[\"']site\.standard\.publication[\"'] [^>]*href *= *%1(?<link>[^%1]+?)%1[^>]*>)");

    static const std::vector<QRegularExpression> linkStandardSitePublicationREs = {
        QRegularExpression(linkStandardSitePublication.arg('"')),
        QRegularExpression(linkStandardSitePublication.arg('\''))
    };

    setInProgress(nullptr);
    qDebug() << "Reply:" << reply->error();

    if (reply->error() != QNetworkReply::NoError)
    {
        linkCardRequestFailed(reply, reply->error());
        return;
    }

    auto card = std::make_unique<LinkCard>(this);
    const auto data = reply->readAll();

    const QString title = matchRegexes(ogTitleREs, data, "title");

    if (!title.isEmpty())
        card->setTitle(toPlainText(title));

    const QString description = matchRegexes(ogDescriptionREs, data, "description");

    if (!description.isEmpty())
        card->setDescription(toPlainText(description));

    qDebug() << QString(data.sliced(0, std::min(data.size(), (qsizetype)1024)));
    QString imgUrlString = matchRegexes(ogImageREs, data, "image");
    qDebug() << "img url:" << imgUrlString;
    const auto& requestUrl = reply->request().url();

    auto getFun = [this](const QString& url, bool retry, bool cookieSaveControl){
        getLinkCard(url, retry, cookieSaveControl); };

    if (retryHack(requestUrl, card->getTitle(), getFun))
        return;

    // Washington post wraps the IMG url in a PHP query like this:
    // https://www.washingtonpost.com/wp-apps/imrs.php?src=https://<img-url>&w=1440
    if (imgUrlString.contains(".php?src=http"))
    {
        const QUrl phpUrl(imgUrlString);
        const QString queryString = phpUrl.query();

        if (!queryString.isEmpty())
        {
            const QUrlQuery query(queryString);
            const QString src = query.queryItemValue("src");
            imgUrlString = src;
            qDebug() << "php scr img url:" << imgUrlString;
        }
        else
        {
            imgUrlString.clear();
        }
    }

    if (!imgUrlString.isEmpty())
    {
        // URL's from Instagram seem to be HTML encoded and contain &amp; instead of just &
        if (imgUrlString.contains("&amp;"))
        {
            imgUrlString = toPlainText(imgUrlString);
            qDebug() << "plain text img url:" << imgUrlString;
        }

        QUrl imgUrl(imgUrlString);

        if (imgUrl.isRelative())
        {
            if (QDir::isAbsolutePath(imgUrlString))
            {
                imgUrl.setHost(requestUrl.host());
                imgUrl.setScheme(requestUrl.scheme());
                imgUrl.setPort(requestUrl.port());
                card->setThumb(imgUrl.toString());
            }
            else
            {
                card->setThumb(requestUrl.toString() + imgUrlString);
            }

            qDebug() << "Relative img url:" << imgUrlString << "url:" << imgUrl << "valid:" << imgUrl.isValid() << "thumb:" << card->getThumb();
        }
        else if (imgUrl.isValid())
        {
            card->setThumb(imgUrlString);
            qDebug() << "Full img url:" << imgUrlString << "url:" << imgUrl << "valid:" << imgUrl.isValid();
        }
        else
        {
            qWarning() << "Invalid img url:" << imgUrlString << "url:" << imgUrl << "valid:" << imgUrl.isValid();
        }
    }

    if (card->isEmpty())
    {
        if (retryCookie(reply, getFun))
        {
            return;
        }
        else if (auto htmlTitle = matchRegexes(htmlTitleREs, data, "title"); !htmlTitle.isEmpty())
        {
            card->setTitle(toPlainText(htmlTitle));
            qDebug() << "Got title from HTML document:" << htmlTitle;
        }
        else
        {
            mCardCache.insert(requestUrl, card.release());
            qDebug() << requestUrl << "has no link card.";
            emit linkCardFailed();
            return;
        }
    }
    else
    {
        if (card->getTitle().isEmpty())
        {
            const auto htmlTitle = matchRegexes(htmlTitleREs, data, "title");

            if (!htmlTitle.isEmpty())
            {
                card->setTitle(toPlainText(htmlTitle));
                qDebug() << "Add title from HTML document:" << htmlTitle;
            }
        }
    }

    std::vector<QString> associatedUris;
    const QString documentUri = matchRegexes(linkStandardSiteDocumentREs, data, "link");

    if (!documentUri.isEmpty())
    {
        qDebug() << "Standard site document:" << documentUri;
        associatedUris.push_back(documentUri);
    }

    const QString publicationUri = matchRegexes(linkStandardSitePublicationREs, data, "link");

    if (!publicationUri.isEmpty())
    {
        qDebug() << "Standard site publication:" << publicationUri;
        associatedUris.push_back(publicationUri);
    }

    card->setLink(requestUrl.toString());
    mCardCache.insert(requestUrl, card.get());
    getEmbedExternalView(card.release(), associatedUris);
}

QString LinkCardReader::toPlainText(const QString& text)
{
    // Texts in linkcard text often contain double encoded ampersands, e.g.
    // &amp;#8216;
    // That should be &#8216;
    QString plain(text);
    plain.replace("&amp;#", "&#");
    return UnicodeFonts::toPlainText(plain);
}

// NOTE: card is inside and owned by cache
void LinkCardReader::getEmbedExternalView(LinkCard* card, const std::vector<QString> associatedUris)
{
    Q_ASSERT(mCardCache.contains(card->getLink()));
    Q_ASSERT(bskyClient());

    if (mEmbedExternalViewInProgress)
    {
        mCardCache.remove(card->getLink());
        return;
    }

    qDebug() << "Get embed external view:" << card->getTitle();

    if (associatedUris.empty())
    {
        emit linkCard(card);
        return;
    }

    mEmbedExternalViewInProgress = true;

    bskyClient()->getEmbedExternalView(card->getLink(), associatedUris,
        [this, presence=getPresence(), card](ATProto::AppBskyEmbed::GetEmbedExternalViewOutput::SharedPtr output){
            if (!presence)
                return;

            mEmbedExternalViewInProgress = false;
            const auto refs = StrongRef::makeList(output->mAssociatedRefs);
            card->setAssociatedRefs(refs);

            if (output->mView && output->mView->mExternal)
            {
                const auto& external = output->mView->mExternal;
                card->setCreatedAt(external->mCreatedAt.value_or(QDateTime{}));
                card->setUpdatedAt(external->mUpdatedAt.value_or(QDateTime{}));
                card->setReadingTime(external->mReadingTime.value_or(0));

                if (external->mSource)
                    card->setSource(ExternalSource(external->mSource));

                const auto profiles = BasicProfile::makeList(external->mAssociatedProfiles);
                card->setAssociatedProfiles(profiles);
            }

            emit linkCard(card);
        },
        [this, presence=getPresence(), card](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to get embed external view:" << error << " - " << msg;
            mEmbedExternalViewInProgress = false;

            // Take card from cache. If the user triggers another lookup, we do not want
            // to serve an incomplete card from cache.
            mCardCache.take(card->getLink());
            card->setParent(this);
            emit linkCardRichEmbedFailed(msg);
            emit linkCard(card);
        });
}

void LinkCardReader::linkCardRequestFailed(QNetworkReply* reply, int errCode)
{
    setInProgress(nullptr);
    const auto url = reply->request().url();
    qDebug() << "Failed to get link:" << url;
    qDebug() << "Error:" << errCode << reply->errorString();
    qDebug() << reply->readAll();

    auto* cookieJar = static_cast<CookieJar*>(mNetwork->cookieJar());
    Q_ASSERT(cookieJar);

    if (!mRetry && cookieJar->setCookiesFromReply(*reply))
    {
        qDebug() << "Cookies stored, retry";
        getLinkCard(url.toString(), true, mCookieSaveControl);
    }
    else if (!mCookieSaveControl)
    {
        qDebug() << "Retry with cookie save control on";
        getLinkCard(url.toString(), false, true);
    }
    else
    {
        emit linkCardFailed();
    }
}

void LinkCardReader::linkCardRequestSslFailed(QNetworkReply* reply)
{
    setInProgress(nullptr);
    qDebug() << "SSL error, failed to get link:" << reply->request().url();
    emit linkCardFailed();
}

void LinkCardReader::redirect(QNetworkReply* reply, const QUrl& redirectUrl)
{
    qDebug() << "Status:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    qDebug() << "Prev url:" << mPrevDestination;
    qDebug() << "Redirect url:" << redirectUrl;

    // Allow: https -> https, http -> http, http -> https
    // Allow https -> http only if the host stays the same
    if (mPrevDestination.scheme() == redirectUrl.scheme() ||
        mPrevDestination.scheme() == "http" ||
        mPrevDestination.host() == redirectUrl.host())
    {
        qDebug() << "Redirect allowed";
        emit reply->redirectAllowed();
    }
    else
    {
        qDebug() << "Redirect not allowed";
    }

    // For DPG media
    // 27-10-26: It seems this is not needed anymore. It breaks link cards from YouTube Shorts!
    // auto* cookieJar = static_cast<CookieJar*>(mNetwork->cookieJar());
    // if (cookieJar)
    //     cookieJar->setCookiesFromReply(*reply);

    mPrevDestination = redirectUrl;
}

void LinkCardReader::getJoinRequestLinkCard(const QUrl& url)
{
    Q_ASSERT(bskyClient());

    if (!bskyClient())
        return;

    const QString link = url.toString();
    const QString code = Chat::getJoinLinkCodeFromUri(link);

    if (code.isEmpty())
    {
        qWarning() << "Cannot get join link code:" << link;
        emit linkCardFailed();
        return;
    }

    bskyClient()->getJoinLinkPreviews({code},
        [this, presence=getPresence(), link](ATProto::ChatBskyGroup::JoinLinkPreviewsOutput::SharedPtr output){
            if (!presence)
                return;

            if (output->mJoinLinkPreviews.size() != 1)
            {
                qWarning() << "Invalid join link previews:" << output->mJoinLinkPreviews.size();
                emit linkCardFailed();
                return;
            }

            const JoinLinkPreview preview =
                std::visit([](auto&& x){ return JoinLinkPreview(*x); }, output->mJoinLinkPreviews.front());

            const QString description = tr("Group chat by @%1\n%2/%3 members")
                    .arg(preview.getOwner().getBasicProfile().getHandle())
                    .arg(preview.getMemberCount())
                    .arg(preview.getMemberLimit());
            auto* card = makeLinkCard(link, preview.getName(), description, {});
            emit linkCard(card);
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to get join link:" << error << " - " << msg;
            emit linkCardFailed();
        });
}

void LinkCardReader::getWebTileLinkCard(const QUrl& url, const ATProto::ATUri& tileAtUri)
{
    Q_ASSERT(bskyClient());

    if (!bskyClient())
        return;

    mWebTileUtils = std::make_unique<WebTileUtils>(this);
    mWebTileUtils->setUserDid(mSkywalker->getUserDid());
    mWebTileUtils->setBskyClient(mSkywalker->getBskyClientHolder());

    mWebTileUtils->getTileRecord(tileAtUri.toString(),
        [this, presence=getPresence(), url](const ATProto::ATUri& atUri, ATProto::IngDaslMasl::Masl::SharedPtr tileRecord){
            if (!presence)
                return;

            const WebTileView view{tileRecord->mTile};
            getWebTileLinkCard(url, atUri, view);
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to get web tile record:" << error << " - " << msg;
            emit linkCardFailed();
        });
}

void LinkCardReader::getWebTileLinkCard(const QUrl& url, const ATProto::ATUri& tileAtUri, const WebTileView& tileView)
{
    const WebTileScreenShot::List screenShots = tileView.getScreenShots();

    if (screenShots.empty())
    {
        qDebug() << "No screen shot:" << url;
        auto* card = makeLinkCard(url.toString(), tileView.getName(), tileView.getDescription(), {});
        emit linkCard(card);
        return;
    }

    const auto& screenShot = screenShots.front();
    const QString path = screenShot.getSource();
    qDebug() << "Screen shot source:" << path << "url:" << url;
    auto resource = tileView.getResource(path);

    if (!resource || !resource->mContentType.startsWith("image/"))
    {
        qWarning() << "Could not get resource for:" << path << "url:" << url;
        auto* card = makeLinkCard(url.toString(), tileView.getName(), tileView.getDescription(), {});
        emit linkCard(card);
        return;
    }

    plcDirectory().getPds(tileAtUri.getAuthority(),
        [this, presence=getPresence(), url, tileAtUri, tileView, resource](const QString& pds){
            if (!presence)
                return;

            auto imgUrl = QString("%1/xrpc/com.atproto.sync.getBlob?did=%2&cid=%3")
                              .arg(pds, tileAtUri.getAuthority(), resource->mSrc->mRefLink);
            qDebug() << "Web tile card image:" << imgUrl;
            auto* card = makeLinkCard(url.toString(), tileView.getName(), tileView.getDescription(), imgUrl);
            emit linkCard(card);
        },
        [this, presence=getPresence(), url, tileView](int error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to resolve pds for:" << url << "error:" << error << " - " << msg;
            auto* card = makeLinkCard(url.toString(), tileView.getName(), tileView.getDescription(), {});
            emit linkCard(card);
        });
}

void LinkCardReader::getFavIcon(const QString& link, bool retry, bool cookieSaveControl)
{
    qDebug() << "Get fav icon:" << link << "retry:" << retry << "cookieSaveControl:" << cookieSaveControl;

    if (mInProgress)
    {
        mInProgress->abort();
        setInProgress(nullptr);
    }

    QUrl url = cleanLink(link);

    if (!url.isValid())
    {
        qWarning() << "Invalid link:" << link;
        emit favIconFailed();
        return;
    }

    if (!retry)
    {
        qDebug() << "Reset cookie jar";
        mNetwork->setCookieJar(new CookieJar);
    }

    QNetworkReply* reply = sendRequest(url, retry, cookieSaveControl);

    connect(reply, &QNetworkReply::finished, this, [this, link, reply]{ extractFavIcon(link, reply); });
    connect(reply, &QNetworkReply::errorOccurred, this, [this, reply](auto errCode){ favIconRequestFailed(reply, errCode); });
    connect(reply, &QNetworkReply::sslErrors, this, [this, reply]{ favIconRequestSslFailed(reply); });
    connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl& url){ redirect(reply, url); });
}

static QString shortenTitle(const QString& title)
{
    // Shorten title by splitting on a separator symbol if possible
    static const QRegularExpression TITLE_RE(R"(([^\-:\|–—•·\(]+)[\-:\|–—•·\()].*)");
    const auto match = TITLE_RE.match(title);
    return match.hasMatch() ? match.captured(1).trimmed() : title;
}

void LinkCardReader::extractFavIcon(const QString& link, QNetworkReply* reply)
{
    setInProgress(nullptr);

    if (reply->error() != QNetworkReply::NoError)
    {
        favIconRequestFailed(reply, reply->error());
        return;
    }

    const auto& requestUrl = reply->request().url();
    const auto data = reply->readAll();
    QString iconUrlString = getIconUrl(data);

    if (!iconUrlString.isEmpty())
    {
        const QUrl iconUrl = reply->url().resolved(iconUrlString);
        iconUrlString = iconUrl.toString();
    }

    static const std::vector<QRegularExpression>& ogTitleREs = getOgTitleREs();
    QString title = matchRegexes(ogTitleREs, data, "title");

    auto getFun = [this](const QString& url, bool retry, bool cookieSaveControl){
        getFavIcon(url, retry, cookieSaveControl); };

    if (retryHack(requestUrl, title, getFun))
        return;

    if (iconUrlString.isEmpty() && title.isEmpty())
    {
        if (retryCookie(reply, getFun))
            return;
    }

    if (title.isEmpty())
    {
        static const std::vector<QRegularExpression>& htmlTitleREs = getHtmlTitleREs();
        title = matchRegexes(htmlTitleREs, data, "title");
    }

    title = toPlainText(title.trimmed());
    title = shortenTitle(title);

    if (iconUrlString.isEmpty())
    {
        tryDefaultFavIcon(link, title);
        return;
    }

    emit favIcon(ProfileLinkView("", "", link, title, iconUrlString));
}

void LinkCardReader::tryDefaultFavIcon(const QString& link, const QString& title)
{
    qDebug() << "Try default favicon:" << link << "title:" << title;
    QUrl url = cleanLink(link);
    QString favIconLink = QString("https://%1/favicon.ico").arg(url.host());
    qDebug() << "Default favicon link:" << favIconLink;
    QUrl favIconUrl(favIconLink);
    QNetworkReply* reply = sendRequest(favIconUrl, false, false);

    connect(reply, &QNetworkReply::finished, this, [this, link, title, reply]{ processDefaultFavIcon(link, title, reply); });
    connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl& url){ redirect(reply, url); });
}

void LinkCardReader::processDefaultFavIcon(const QString& link, const QString& title, QNetworkReply* reply)
{
    qDebug() << "Default favicon reply:" << reply->error();
    setInProgress(nullptr);

    if (reply->error() != QNetworkReply::NoError)
    {
        qDebug() << "No default favicon found.";

        if (title.isEmpty())
            emit favIconFailed();
        else
            emit favIcon(ProfileLinkView("", "", link, title, ""));

        return;
    }

    const QString iconUrlString = reply->request().url().toString();
    qDebug() << "Default favicon found:" << iconUrlString;
    emit favIcon(ProfileLinkView("", "", link, title, iconUrlString));
}

QString LinkCardReader::getIconUrl(const QByteArray& data)
{
    QStringList iconLinks = HtmlUtils::extractIconLinkElements(data);

    if (iconLinks.empty())
    {
        qDebug() << "No links found";
        return {};
    }

    return selectBestIconUrl(iconLinks);
}

static int getSize(const QString& sizes)
{
    static const QRegularExpression SIZES_RE(R"(([0-9])+x[0-9]+)");
    const auto match = SIZES_RE.match(sizes);

    if (!match.hasMatch())
        return 0;

    const QString size = match.captured(1);
    return size.toInt();
}

static QString getAttr(const std::unordered_map<QString, QString>& linkAttrs, const QString& attr)
{
    const QString value = HtmlUtils::getAttrValue(linkAttrs, attr);
    return attr != "href" ? value.toLower() : value;
}

static QString getImageType(const std::unordered_map<QString, QString>& linkAttrs)
{
    QString type = getAttr(linkAttrs, "type");

    if (!type.isEmpty())
    {
        if (type.startsWith("image/"))
        {
            const QString imageType = type.slice(6);
            return imageType == "x-icon" ? "ico" : imageType;
        }
    }

    QString href = getAttr(linkAttrs, "href");
    const auto hrefParts = href.split('.');

    if (hrefParts.size() < 2)
        return {};

    if (hrefParts.last().size() > 4 || hrefParts.last().size() < 3)
        return {};

    return hrefParts.last();
}

static bool isBetterIconLink(const QString& lhsLink, const QString& rhsLink,
                         const std::unordered_map<QString, std::unordered_map<QString, QString>>& linkAttrs)
{
    qDebug() << "lhs:" << lhsLink << "rhs:" << rhsLink;
    static const int PREFERRED_SIZE = 48 * 4;

    if (rhsLink.isEmpty())
        return true;

    if (lhsLink.isEmpty())
        return false;

    const auto& lhsAttrs = linkAttrs.at(lhsLink);
    const auto& rhsAttrs = linkAttrs.at(rhsLink);
    const QString lhsRel = getAttr(lhsAttrs, "rel");
    const QString rhsRel = getAttr(rhsAttrs, "rel");

    if (lhsRel != rhsRel)
    {
        if (lhsRel == "apple-touch-icon")
            return true;

        if (rhsRel == "apple-touch-icon")
            return false;

        if (lhsRel == "icon")
            return true;

        if (rhsRel == "icon")
            return false;

        if (lhsRel == "mask-icon")
            return false;

        if (rhsRel == "mask-icon")
            return true;
    }

    if (lhsRel != "apple-touch-icon")
    {
        QString lhsType = getImageType(lhsAttrs);
        QString rhsType = getImageType(rhsAttrs);

        if (lhsType != rhsType)
        {
            if (lhsType == "png")
                return true;

            if (rhsType == "png")
                return false;

            if (lhsType == "jpeg" || lhsType == "jpg")
                return true;

            if (rhsType == "jpeg" || rhsType == "jpg")
                return false;

            if (lhsType == "webp")
                return true;

            if (rhsType == "webp")
                return false;

            if (lhsType == "ico")
                return true;

            if (rhsType == "ico")
                return false;
        }
    }

    if (lhsAttrs.contains("sizes") && rhsAttrs.contains("sizes"))
    {
        const int lhsSize = getSize(getAttr(lhsAttrs, "sizes"));

        if (lhsSize == PREFERRED_SIZE)
            return true;

        if (lhsSize <= 0)
            return false;

        const int rhsSize = getSize(getAttr(rhsAttrs, "sizes"));

        if (rhsSize <= 0)
            return true;

        if (rhsSize == PREFERRED_SIZE)
            return false;

        if (lhsSize < PREFERRED_SIZE)
            return rhsSize > lhsSize;
        else
            return rhsSize < lhsSize;
    }

    return false;
}

QString LinkCardReader::selectBestIconUrl(const QStringList& iconLinks)
{
    static const QString attrReStr(R"(([a-zA-Z_:][-a-zA-Z0-9_:.]*)\s*=\s*%1([^%1]*)%1)");
    static const std::vector<QRegularExpression> attrREs = {
        QRegularExpression(attrReStr.arg('"')),
        QRegularExpression(attrReStr.arg('\''))
    };

    // link -> (attr, value)
    HtmlUtils::ElementAttrs linkAttrs = HtmlUtils::getAttributes(iconLinks);

    for (const auto& link : iconLinks)
    {
        const auto& attrs = linkAttrs[link];

        if (!attrs.contains("rel") || !attrs.contains("href"))
        {
            qWarning() << "Invalid link:" << link;
            linkAttrs.erase(link);
        }
    }

    QString bestLink;

    for (const auto& [link, attrMap] : linkAttrs)
    {
        qDebug() << link << "best:" << bestLink;

        if (isBetterIconLink(link, bestLink, linkAttrs))
            bestLink = link;
    }

    if (bestLink.isEmpty())
        return {};

    const auto bestAttrs = linkAttrs.at(bestLink);
    const QString href = getAttr(bestAttrs, "href");
    qDebug() << "Best icon url:" << href;
    return href;
}

void LinkCardReader::favIconRequestFailed(QNetworkReply* reply, int errCode)
{
    setInProgress(nullptr);
    const auto url = reply->request().url();
    qDebug() << "Failed to get fav icon:" << url;
    qDebug() << "Error:" << errCode << reply->errorString();
    qDebug() << reply->readAll();

    auto* cookieJar = static_cast<CookieJar*>(mNetwork->cookieJar());
    Q_ASSERT(cookieJar);

    if (!mRetry && cookieJar->setCookiesFromReply(*reply))
    {
        qDebug() << "Cookies stored, retry";
        getFavIcon(url.toString(), true, mCookieSaveControl);
    }
    else if (!mCookieSaveControl)
    {
        qDebug() << "Retry with cookie save control on";
        getFavIcon(url.toString(), false, true);
    }
    else
    {
        emit favIconFailed();
    }
}

void LinkCardReader::favIconRequestSslFailed(QNetworkReply* reply)
{
    setInProgress(nullptr);
    qDebug() << "SSL error, failed to get fav icon:" << reply->request().url();
    emit favIconFailed();
}

ProfileLinkView LinkCardReader::makeProfileLinkView(const QString& uri, const QString& cid, const QString& url, const QString& title, const QString& icon)
{
    return ProfileLinkView(uri, cid, url, title, icon);
}

}
