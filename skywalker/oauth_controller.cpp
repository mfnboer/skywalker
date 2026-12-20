// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "oauth_controller.h"

#ifdef Q_OS_ANDROID
#include "jni_callback.h"
#else
#include "file_utils.h"
#endif

#include <atproto/lib/oauth.h>
#include <QTcpServer>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <QEventLoop>
#include <QRandomGenerator>
#include <qt6keychain/keychain.h>
#endif

namespace Skywalker {

static constexpr char const* CLIENT_ID = "https://thereforeiam.eu/skywalker/oauth/client-metadata.json";

const QStringList SCOPE = {
    ATProto::OAuth::SCOPE_ATPROTO,
    "account:email?action=read",

    "repo:app.bsky.actor.contentVisibilityDeclaration",
    "repo:app.bsky.actor.link",
    "repo:app.bsky.actor.profile",
    "repo:app.bsky.actor.status",
    "repo:app.bsky.feed.like",
    "repo:app.bsky.feed.post",
    "repo:app.bsky.feed.postgate",
    "repo:app.bsky.feed.repost",
    "repo:app.bsky.feed.threadgate",
    "repo:app.bsky.graph.block",
    "repo:app.bsky.graph.follow",
    "repo:app.bsky.graph.list",
    "repo:app.bsky.graph.listblock",
    "repo:app.bsky.graph.listitem",
    "repo:app.bsky.graph.referencelistoptout",
    "repo:app.bsky.graph.starterpack",
    "repo:app.bsky.notification.declaration",
    "repo:chat.bsky.actor.declaration",

    "repo:community.lexicon.calendar.rsvp",

    "repo:ing.dasl.install",

    "blob:image/*",
    "blob:video/*",

    "rpc:app.bsky.actor.getPreferences?aud=*",
    "rpc:app.bsky.actor.getProfile?aud=*",
    "rpc:app.bsky.actor.getProfiles?aud=*",
    "rpc:app.bsky.actor.getSuggestions?aud=*",
    "rpc:app.bsky.actor.putPreferences?aud=*",
    "rpc:app.bsky.actor.searchActors?aud=*",
    "rpc:app.bsky.actor.searchActorsTypeahead?aud=*",

    "rpc:app.bsky.bookmark.createBookmark?aud=*",
    "rpc:app.bsky.bookmark.deleteBookmark?aud=*",
    "rpc:app.bsky.bookmark.getBookmarks?aud=*",

    "rpc:app.bsky.draft.createDraft?aud=*",
    "rpc:app.bsky.draft.deleteDraft?aud=*",
    "rpc:app.bsky.draft.getDrafts?aud=*",
    "rpc:app.bsky.draft.updateDraft?aud=*",

    "rpc:app.bsky.embed.getEmbedExternalView?aud=*",

    "rpc:app.bsky.feed.getActorFeeds?aud=*",
    "rpc:app.bsky.feed.getActorLikes?aud=*",
    "rpc:app.bsky.feed.getAuthorFeed?aud=*",
    "rpc:app.bsky.feed.getFeed?aud=*",
    "rpc:app.bsky.feed.getFeedGenerator?aud=*",
    "rpc:app.bsky.feed.getFeedGenerators?aud=*",
    "rpc:app.bsky.feed.getFeedSkeleton?aud=*",
    "rpc:app.bsky.feed.getLikes?aud=*",
    "rpc:app.bsky.feed.getListFeed?aud=*",
    "rpc:app.bsky.feed.getPostThread?aud=*",
    "rpc:app.bsky.feed.getPosts?aud=*",
    "rpc:app.bsky.feed.getPostVersions?aud=*",
    "rpc:app.bsky.feed.getQuotes?aud=*",
    "rpc:app.bsky.feed.getRepostedBy?aud=*",
    "rpc:app.bsky.feed.getSuggestedFeeds?aud=*",
    "rpc:app.bsky.feed.getTimeline?aud=*",
    "rpc:app.bsky.feed.searchPosts?aud=*",
    "rpc:app.bsky.feed.searchPostsV2?aud=*",
    "rpc:app.bsky.feed.sendInteractions?aud=*",

    "rpc:app.bsky.graph.getActorStarterPacks?aud=*",
    "rpc:app.bsky.graph.getBlocks?aud=*",
    "rpc:app.bsky.graph.getFollowers?aud=*",
    "rpc:app.bsky.graph.getFollows?aud=*",
    "rpc:app.bsky.graph.getKnownFollowers?aud=*",
    "rpc:app.bsky.graph.getList?aud=*",
    "rpc:app.bsky.graph.getListBlocks?aud=*",
    "rpc:app.bsky.graph.getListMutes?aud=*",
    "rpc:app.bsky.graph.getLists?aud=*",
    "rpc:app.bsky.graph.getListsWithMembership?aud=*",
    "rpc:app.bsky.graph.getMutes?aud=*",
    "rpc:app.bsky.graph.getStarterPack?aud=*",
    "rpc:app.bsky.graph.getStarterPacks?aud=*",
    "rpc:app.bsky.graph.getStarterPacksWithMembership?aud=*",
    "rpc:app.bsky.graph.searchStarterPacksV2?aud=*",
    "rpc:app.bsky.graph.getSuggestedFollowsByActor?aud=*",
    "rpc:app.bsky.graph.muteActor?aud=*",
    "rpc:app.bsky.graph.muteActorList?aud=*",
    "rpc:app.bsky.graph.muteThread?aud=*",
    "rpc:app.bsky.graph.unmuteActor?aud=*",
    "rpc:app.bsky.graph.unmuteActorList?aud=*",
    "rpc:app.bsky.graph.unmuteThread?aud=*",

    "rpc:app.bsky.labeler.getServices?aud=*",

    "rpc:app.bsky.notification.getPreferences?aud=*",
    "rpc:app.bsky.notification.getUnreadCount?aud=*",
    "rpc:app.bsky.notification.listActivitySubscriptions?aud=*",
    "rpc:app.bsky.notification.listNotifications?aud=*",
    "rpc:app.bsky.notification.putActivitySubscription?aud=*",
    "rpc:app.bsky.notification.putPreferences?aud=*",
    "rpc:app.bsky.notification.putPreferencesV2?aud=*",
    "rpc:app.bsky.notification.updateSeen?aud=*",

    "rpc:app.bsky.unspecced.getPopularFeedGenerators?aud=*",
    "rpc:app.bsky.unspecced.getSuggestedStarterPacks?aud=*",
    "rpc:app.bsky.unspecced.getSuggestedUsers?aud=*",
    "rpc:app.bsky.unspecced.getTrends?aud=*",

    "rpc:app.bsky.video.getJobStatus?aud=*",
    "rpc:app.bsky.video.getUploadLimits?aud=*",
    "rpc:app.bsky.video.uploadVideo?aud=*",

    "rpc:chat.bsky.convo.acceptConvo?aud=*",
    "rpc:chat.bsky.convo.addReaction?aud=*",
    "rpc:chat.bsky.convo.deleteMessageForSelf?aud=*",
    "rpc:chat.bsky.convo.getConvo?aud=*",
    "rpc:chat.bsky.convo.getConvoAvailability?aud=*",
    "rpc:chat.bsky.convo.getConvoForMembers?aud=*",
    "rpc:chat.bsky.convo.getConvoMembers?aud=*",
    "rpc:chat.bsky.convo.getUnreadCounts?aud=*",
    "rpc:chat.bsky.convo.getMessages?aud=*",
    "rpc:chat.bsky.convo.leaveConvo?aud=*",
    "rpc:chat.bsky.convo.listConvoRequests?aud=*",
    "rpc:chat.bsky.convo.listConvos?aud=*",
    "rpc:chat.bsky.convo.lockConvo?aud=*",
    "rpc:chat.bsky.convo.muteConvo?aud=*",
    "rpc:chat.bsky.convo.removeReaction?aud=*",
    "rpc:chat.bsky.convo.sendMessage?aud=*",
    "rpc:chat.bsky.convo.unlockConvo?aud=*",
    "rpc:chat.bsky.convo.unmuteConvo?aud=*",
    "rpc:chat.bsky.convo.updateAllRead?aud=*",
    "rpc:chat.bsky.convo.updateRead?aud=*",

    "rpc:chat.bsky.group.addMembers?aud=*",
    "rpc:chat.bsky.group.approveJoinRequest?aud=*",
    "rpc:chat.bsky.group.createGroup?aud=*",
    "rpc:chat.bsky.group.createJoinLink?aud=*",
    "rpc:chat.bsky.group.disableJoinLink?aud=*",
    "rpc:chat.bsky.group.editGroup?aud=*",
    "rpc:chat.bsky.group.editJoinLink?aud=*",
    "rpc:chat.bsky.group.enableJoinLink?aud=*",
    "rpc:chat.bsky.group.getJoinLinkPreviews?aud=*",
    "rpc:chat.bsky.group.listJoinRequests?aud=*",
    "rpc:chat.bsky.group.listMutualGroups?aud=*",
    "rpc:chat.bsky.group.rejectJoinRequest?aud=*",
    "rpc:chat.bsky.group.removeMembers?aud=*",
    "rpc:chat.bsky.group.requestJoin?aud=*",
    "rpc:chat.bsky.group.updateJoinRequestsRead?aud=*",
    "rpc:chat.bsky.group.withdrawJoinRequest?aud=*",

    "rpc:chat.bsky.notification.getPreferences?aud=*",
    "rpc:chat.bsky.notification.putPreferences?aud=*",

    "rpc:com.atproto.moderation.createReport?aud=*",

    "rpc:com.atproto.repo.uploadBlob?aud=*",

    "rpc:tools.ozone.inbox.appealActionedSubject?aud=*",
    "rpc:tools.ozone.inbox.getAccountStatus?aud=*",
    "rpc:tools.ozone.inbox.getActionedSubject?aud=*",
    "rpc:tools.ozone.inbox.getNotificationPreferences?aud=*",
    "rpc:tools.ozone.inbox.getReport?aud=*",
    "rpc:tools.ozone.inbox.getUnreadCount?aud=*",
    "rpc:tools.ozone.inbox.listActionedSubjects?aud=*",
    "rpc:tools.ozone.inbox.listReports?aud=*",
    "rpc:tools.ozone.inbox.putNotificationPreferences?aud=*",
    "rpc:tools.ozone.inbox.updateSeen?aud=*"
};

QString OAuthController::getClientId()
{
    return CLIENT_ID;
}

QStringList OAuthController::getScope()
{
    return SCOPE;
}

std::optional<ATProto::OAuth::ScopeCheck> OAuthController::getScopeToCheckOnResume()
{
    return {{
        "rpc:app.bsky.feed.getPostVersions?aud=*",
        "Please login again to get the latest features."
    }};
}

#ifdef DEBUG
QString OAuthController::getTestClientId()
{
    return "https://thereforeiam.eu/skywalker/oauth/test-client-metadata.json";
}

QStringList OAuthController::getTestScope()
{
    return SCOPE;
}
#endif

#ifndef Q_OS_ANDROID
QString OAuthController::getKeyStorageFilename(const QString& did)
{
    return QString("%1/dpop.pem").arg(FileUtils::getAppDataPath(did));
}

static constexpr char const* LEGACY_PASS_PHRASE = "Rage! Rage! Against the dying of the light.";

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
static constexpr char const* KEYCHAIN_SERVICE = "Skywalker";
static constexpr char const* DPOP_PASS_PHRASE_KEY = "dpop-key-passphrase";

// Runs a keychain job and waits for it. The job is deleted by the keychain after finishing.
static QKeychain::Error runKeychainJob(QKeychain::Job* job, QString* text = nullptr, QString* errorString = nullptr)
{
    QEventLoop loop;
    QKeychain::Error error = QKeychain::NoError;
    QObject::connect(job, &QKeychain::Job::finished, &loop, [&](QKeychain::Job* finishedJob) {
        error = finishedJob->error();

        if (errorString)
            *errorString = finishedJob->errorString();

        if (text)
            *text = static_cast<QKeychain::ReadPasswordJob*>(finishedJob)->textData();

        loop.quit();
    });
    job->start();
    loop.exec();
    return error;
}

static QString createDpopKeyPassPhrase()
{
    QByteArray random(32, 0);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(random.data()), random.size() / sizeof(quint32));
    return QString::fromLatin1(random.toBase64());
}
#endif

QString OAuthController::getDpopKeyPassPhrase()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    static QString passPhrase;
    static bool keyringUnavailable = false;

    if (!passPhrase.isEmpty())
        return passPhrase;

    if (keyringUnavailable)
        return LEGACY_PASS_PHRASE;

    auto* readJob = new QKeychain::ReadPasswordJob(KEYCHAIN_SERVICE);
    readJob->setKey(DPOP_PASS_PHRASE_KEY);
    QString text, errorString;
    QKeychain::Error error = runKeychainJob(readJob, &text, &errorString);

    if (error == QKeychain::NoError && !text.isEmpty())
    {
        passPhrase = text;
        return passPhrase;
    }

    if (error == QKeychain::NoError || error == QKeychain::EntryNotFound)
    {
        const QString newPassPhrase = createDpopKeyPassPhrase();
        auto* writeJob = new QKeychain::WritePasswordJob(KEYCHAIN_SERVICE);
        writeJob->setKey(DPOP_PASS_PHRASE_KEY);
        writeJob->setTextData(newPassPhrase);
        error = runKeychainJob(writeJob, nullptr, &errorString);

        if (error == QKeychain::NoError)
        {
            passPhrase = newPassPhrase;
            return passPhrase;
        }
    }

    // Do not store the key under a passphrase that cannot be found again.
    qWarning() << "System keyring unavailable for DPoP key passphrase:" << errorString;
    keyringUnavailable = true;
    return LEGACY_PASS_PHRASE;
#else
    return LEGACY_PASS_PHRASE;
#endif
}

void OAuthController::migrateDpopKeyFile(const QString& path)
{
    const QString passPhrase = getDpopKeyPassPhrase();

    if (passPhrase == LEGACY_PASS_PHRASE || !QFile::exists(path))
        return;

    if (!ATProto::JsonWebKey::load(path, passPhrase).isNull())
        return;

    auto key = ATProto::JsonWebKey::load(path, LEGACY_PASS_PHRASE);

    if (key.isNull())
    {
        qWarning() << "Cannot decrypt DPoP key file:" << path;
        return;
    }

    qDebug() << "Re-encrypt DPoP key file";

    if (!key.save(path, passPhrase))
        qWarning() << "Failed to save DPoP key file:" << path;
}
#endif

bool OAuthController::start(const RedirectCb& redirectCb)
{
#ifndef Q_OS_ANDROID
    qDebug() << "Start HTTP server";
    auto* tcpServer = new QTcpServer();

    mHttpServer.route("/oauth/callback",
        [redirectCb](const QHttpServerRequest& request, QHttpServerResponder& responder){
            qDebug() << "oauth callback:" << request.url();
            redirectCb(request.url());

            // Answer with a page. An empty response can make a browser start a download.
            static const QByteArray PAGE =
                "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Skywalker</title></head>"
                "<body style=\"font-family:sans-serif;text-align:center;margin-top:20vh\">"
                "<h2>Sign-in complete</h2><p>You can close this tab and return to Skywalker.</p></body></html>";
            responder.write(PAGE, "text/html; charset=utf-8", QHttpServerResponder::StatusCode::Ok);
        });

    if (!tcpServer->listen(QHostAddress::LocalHost, LISTEN_PORT) || !mHttpServer.bind(tcpServer))
    {
        qWarning() << "Failed to listen on port:" << LISTEN_PORT;
        delete tcpServer;
        return false;
    }

    qDebug() << "Listening on port:" << tcpServer->serverPort();
    return true;
#else
    // Intent handling may not have started yet. Make sure it is.
    JNICallbackListener::handlePendingIntent();
    mRedirectCb = redirectCb;
    return true;
#endif
}

void OAuthController::redirect(const QString& url)
{
    qDebug() << "Redirect:" << url;

    if (!mRedirectCb)
    {
        qWarning() << "Redirect call back not set";
        return;
    }

    mRedirectCb(url);
}

}
