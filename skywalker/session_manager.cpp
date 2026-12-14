// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#include "session_manager.h"
#include <sky_tools/network_holder.h>
#include "oauth_controller.h"
#include "skywalker.h"
#include <sky_tools/app_definitions.h>

namespace Skywalker {

using namespace std::chrono_literals;

static constexpr auto SESSION_REFRESH_DELAY = 11s;
static constexpr auto NOTIFICATION_REFRESH_DELAY = 5s;
static constexpr auto NOTIFICATION_REFRESH_INTERVAL = 61s;
static constexpr auto NOTIFICATION_REFRESH_ACTIVE_USER_INTERVAL = 29s;
static constexpr auto CACHE_TIMEOUT = 30s;

SessionManager::SessionManager(QObject* parent) :
    QObject(parent)
{
}

SessionManager::SessionManager(Skywalker* skywalker, QObject* parent) :
    QObject(parent),
    mSkywalker(skywalker),
    mUserSettings(skywalker->getUserSettings())
{
    Q_ASSERT(skywalker);

    mCacheTimer.setSingleShot(true);

    connect(&mCacheTimer, &QTimer::timeout, this, [this]{ clearCache(); });

    connect(mUserSettings, &UserSettings::notificationsForAllAccountsChanged, this, [this]{
        if (mUserSettings->getNotificationsForAllAccounts(mSkywalker->getUserDid()))
            enableNotificationsNonActiveUsers();
        else
            disableNotificationsNonActiveUsers();

        emit nonActiveNotificationsChanged();
    });
}

void SessionManager::resumeAndRefreshNonActiveUsers()
{
    const auto activeDid = mSkywalker->getUserDid();
    const auto dids = mUserSettings->getUserDidList();

    for (const auto& did : dids)
    {
        if (did != activeDid)
            resumeAndRefreshSession(did);
    }
}

void SessionManager::clear()
{
    mNonActiveUsers.clear();
    mExpiredUsers.clear();
    mDidSessionMap.clear();

    emit nonActiveUsersChanged();

    // All sessions are cleared, so count is now zero.
    emit activeUserUnreadNotificationCountChanged();

    if (mUserSettings->getNotificationsForAllAccounts(mSkywalker->getUserDid()))
        emit nonActiveNotificationsChanged();
}

void SessionManager::insertSession(const QString& did, ATProto::Client* client)
{
    Session::Ptr managedSession = createSession(did, nullptr, client);
    insertSession(did, std::move(managedSession));
}

bool SessionManager::resumeAndRefreshSession(const QString& did)
{
    qDebug() << "Resume and refresh session:" << did;
    const auto session = mUserSettings->getSavedSession(did);

    if (!session)
    {
        qDebug() << "No saved session:" << did;
        addExpiredUser(did);
        return false;
    }

    qDebug() << "Session:" << session->mDid << session->mAccessJwt << session->mRefreshJwt;
    const auto pdsDpopNonce = mUserSettings->getPdsDpopNonce(did);

    auto xrpc = std::make_unique<Xrpc::Client>(NetworkHolder::network(), "", pdsDpopNonce);
    xrpc->setUserAgent(AppDefinitions::getUserAgentString());
    xrpc->setOAuthNewTokensCb(mUserSettings->getTokenSetter(did));

    connect(xrpc.get(), &Xrpc::Client::pdsDpopNonceChanged, this,
        [this, did](const QString nonce){ mUserSettings->setPdsDpopNonce(did, std::move(nonce)); });
    connect(xrpc.get(), &Xrpc::Client::authDpopNonceChanged, this,
        [this, did](const QString nonce){ mUserSettings->setAuthDpopNonce(did, std::move(nonce)); });

    auto rawBsky = std::make_unique<ATProto::Client>(std::move(xrpc), this);
    rawBsky->setServiceAppView(mUserSettings->getServiceAppView(did));
    rawBsky->setServiceChat(mUserSettings->getServiceChat(did));
    rawBsky->setServiceHostVideo(mUserSettings->getServiceVideoHost(did));
    rawBsky->setServiceDidVideo(mUserSettings->getServiceVideoDid(did));
    rawBsky->setServiceModeration(mUserSettings->getServiceModeration(did));
    auto* bsky = rawBsky.get();
    Session::Ptr managedSession = createSession(did, std::move(rawBsky), bsky);
    insertSession(did, std::move(managedSession));

    const int refreshDelayCount = mDidSessionMap.size() - 1;
    resumeAndRefreshSession(mDidSessionMap[did]->mBsky, *session, refreshDelayCount);
    return true;
}

void SessionManager::resumeAndRefreshSession(ATProto::Client* client, const ATProto::ComATProtoServer::Session& session,
                                             int refreshDelayCount, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    const QString did = session.mDid;
    const bool useOAuth = mUserSettings->getOAuthEnabled(did);

    if (useOAuth)
    {
#if defined(Q_OS_ANDROID)
        const QString alias = mUserSettings->getOAuthDpopKeyAlias(did);
        client->oauthSetDpopKeyAlias(alias);
#else
        const QString path = OAuthController::getKeyStorageFilename(did);
        OAuthController::migrateDpopKeyFile(path);
        client->oauthLoadDpopKey(path, OAuthController::getDpopKeyPassPhrase());
#endif
        const auto authDpopNonce = mUserSettings->getAuthDpopNonce(did);

        client->oauthResumeSession(OAuthController::getClientId(), session,
            OAuthController::getScopeToCheckOnResume(),
            [this, did, refreshDelayCount, successCb, errorCb]{
                resumeAndRefreshSessionSuccess(did, refreshDelayCount, successCb, errorCb);
            },
            [this, did, errorCb](const QString& error, const QString& msg, const QString& accessToken, const QString& refreshToken){
                qWarning() << "Session could not be resumed:" << error << " - " << msg;

                if (ATProto::ATProtoErrorMsg::isTokenFailure(error))
                    mUserSettings->clearTokens(did); // calls sync
                else
                    mUserSettings->saveTokens(did, accessToken, refreshToken);

                deleteSession(did);

                if (errorCb)
                    errorCb(error, msg);
            },
            authDpopNonce);
    }
    else
    {
        client->resumeAndRefreshSession(session,
            [this, did, refreshDelayCount, successCb, errorCb]{
                resumeAndRefreshSessionSuccess(did, refreshDelayCount, successCb, errorCb);
            },
            [this, did, errorCb](const QString& error, const QString& msg, const QString& accessJwt, const QString& refreshJwt){
                qWarning() << "Session could not be resumed:" << error << " - " << msg << "did:" << did;
                // NOTE: token errors are handled by resumeAndRefreshSessionSuccess
                mUserSettings->saveTokens(did, accessJwt, refreshJwt); // calls sync
                deleteSession(did);

                if (errorCb)
                    errorCb(error, msg);
            });
    }
}

void SessionManager::resumeAndRefreshSessionSuccess(
    const QString& did, int refreshDelayCount,
    const SuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Session resumed:" << did;
    auto* session = getSession(did);

    if (!session)
    {
        if (errorCb)
            errorCb("NoSession", "No session");

        return;
    }

    auto& bsky = session->mBsky;
    mUserSettings->saveSession(*bsky->getSession());
    mUserSettings->sync();

    // Timers for the active user are started by Skywalker::resumeAndRefreshSession()
    if (did != mSkywalker->getUserDid())
    {
        startRefreshTimers(did, refreshDelayCount);

        if (session->mNonActiveUser)
            session->mNonActiveUser->init();
    }

    if (successCb)
        successCb();
}

void SessionManager::startRefreshTimers()
{
    int refreshDelayCount = 1;

    for (const auto& [did, _] : mDidSessionMap)
    {
        if (did == mSkywalker->getUserDid())
            startRefreshTimers(did, 0);
        else
            startRefreshTimers(did, refreshDelayCount++);
    }
}

void SessionManager::stopRefreshTimers()
{
    for (const auto& [did, _] : mDidSessionMap)
        stopRefreshTimers(did);
}

void SessionManager::saveTokens()
{
    for (const auto& [_, session] : mDidSessionMap)
    {
        if (session->mBsky)
        {
            auto* atprotoSession = session->mBsky->getSession();

            if (atprotoSession)
                mUserSettings->saveSession(*atprotoSession);
        }
    }

    mUserSettings->sync();
}

void SessionManager::updateTokens()
{
    for (const auto& [did, session] : mDidSessionMap)
    {
        auto savedSession = mUserSettings->getSession(did);

        if (!session->mBsky || !session->mBsky->getSession())
            continue;

        qDebug() << "Update tokens:" << did;

        // The offline message checker may have refreshed tokens. Update these tokens
        // so we do not use an old token for refreshing below.
        if (!savedSession.mRefreshJwt.isEmpty())
            session->mBsky->updateSessionTokens(savedSession.mAccessJwt, savedSession.mRefreshJwt);
        else
            qWarning() << "No tokens:" << did;

        const QString pdsNonce = mUserSettings->getPdsDpopNonce(did);
        const QString authNonce = mUserSettings->getAuthDpopNonce(did);
        session->mBsky->setDpopNonces(pdsNonce, authNonce);
    }
}

void SessionManager::clearCache()
{
    qDebug() << "Clear cache";

    for (const auto& [_, session] : mDidSessionMap)
    {
        if (session->mNonActiveUser)
            session->mNonActiveUser->clearObjectsForAction();
    }
}

SessionManager::Session::Ptr SessionManager::createSession(const QString& did, ATProto::Client::SharedPtr rawBsky, ATProto::Client* bsky)
{
    Q_ASSERT(!mSkywalker->getUserDid().isEmpty());
    auto session = std::make_unique<Session>();
    session->mSharedBsky = rawBsky;
    session->mBsky = bsky;
    session->mRefreshNotificationInitialDelayTimer.setSingleShot(true);

    if (did != mSkywalker->getUserDid())
    {
        const BasicProfile profile = mUserSettings->getUser(did);

        if (!profile.getHandle().isEmpty())
        {
            session->mNonActiveUser = std::make_unique<NonActiveUser>(
                profile, false, session->mSharedBsky, this, this);
        }
        else
        {
            qWarning() << "Invalid user:" << did;
        }
    }

    connect(&session->mRefreshNotificationInitialDelayTimer, &QTimer::timeout, this, [this, did]{
        auto* session = getSession(did);

        if (session)
        {
            if (did == mSkywalker->getUserDid())
                session->mRefreshNotificationTimer.start(NOTIFICATION_REFRESH_ACTIVE_USER_INTERVAL);
            else
                session->mRefreshNotificationTimer.start(NOTIFICATION_REFRESH_INTERVAL);
        }
    });

    connect(&session->mRefreshNotificationTimer, &QTimer::timeout, this, [this, did]{
        refreshNotificationCount(did);
    });

    return session;
}

void SessionManager::insertSession(const QString& did, Session::Ptr session)
{
    auto* nonActiveUser = session->mNonActiveUser.get();
    mDidSessionMap[did] = std::move(session);

    if (!nonActiveUser)
        return;

    addNonActiveUser(nonActiveUser);
}

void SessionManager::deleteSession(const QString& did)
{
    if (!mDidSessionMap.contains(did))
        return;

    qDebug() << "Delete session:" << did;

    // Do not destroy the active user, it can be in use e.g. in a list of non-active
    // users showing in the UI.
    auto& session = mDidSessionMap[did];
    NonActiveUser::Ptr nonActiveUser = std::move(session->mNonActiveUser);
    mDidSessionMap.erase(did);

    if (!nonActiveUser)
        return;

    nonActiveUser->expireSession();
    mExpiredUsers.push_back(std::move(nonActiveUser));

    qDebug() << "Session expired:" << did;
    mNonActiveUsers.erase(
        std::remove_if(mNonActiveUsers.begin(), mNonActiveUsers.end(), [did](NonActiveUser* user){ return user->getProfile().getDid() == did; })
    );

    if (mUserSettings->getNotificationsForAllAccounts(mSkywalker->getUserDid()))
        emit nonActiveNotificationsChanged();
}

void SessionManager::addNonActiveUser(NonActiveUser* nonActiveUser)
{
    Q_ASSERT(nonActiveUser);

    if (!nonActiveUser)
        return;

    mNonActiveUsers.push_back(nonActiveUser);

    std::sort(mNonActiveUsers.begin(), mNonActiveUsers.end(),
              [](const NonActiveUser* lhs, const NonActiveUser* rhs){
                  return lhs->getProfile().getHandle() < rhs->getProfile().getHandle();
              });

    emit nonActiveUsersChanged();

    if (mUserSettings->getNotificationsForAllAccounts(mSkywalker->getUserDid()))
        emit nonActiveNotificationsChanged();
}

void SessionManager::addExpiredUser(const QString& did)
{
    BasicProfile profile = mUserSettings->getUser(did);

    if (profile.getHandle().isEmpty())
    {
        qWarning() << "Invalid user:" << did;
        return;
    }

    auto expiredUser = std::make_unique<NonActiveUser>(profile, true, nullptr, this, this);
    mExpiredUsers.push_back(std::move(expiredUser));
    addNonActiveUser(mExpiredUsers.back().get());
}

SessionManager::Session* SessionManager::getSession(const QString& did) const
{
    if (!mDidSessionMap.contains(did))
        return nullptr;

    auto& session = mDidSessionMap.at(did);

    if (!session->mBsky)
    {
        qWarning() << "Session is not active:" << did;
        return nullptr;
    }

    return session.get();
}

void SessionManager::startRefreshTimers(const QString& did, int initialDelayCount)
{
    qDebug() << "Start refresh timers:" << did;
    auto* session = getSession(did);

    if (!session)
        return;

    session->mBsky->startAutoRefresh(initialDelayCount * SESSION_REFRESH_DELAY,
        [this, did]{
            auto* session = getSession(did);

            if (!session)
                return;

            mUserSettings->saveSession(*session->mBsky->getSession());
            mUserSettings->syncLater();
        },
        [this, did](const QString& msg){
            qWarning() << "Session expired:" << msg;
            mUserSettings->clearTokens(did);

            if (did == mSkywalker->getUserDid())
                emit activeSessionExpired(msg);
            else
                deleteSession(did);
        });

    const QString userDid = mSkywalker->getUserDid();

    if (did == userDid || mUserSettings->getNotificationsForAllAccounts(userDid))
        startNotificationRefreshTimers(did, initialDelayCount);
}

void SessionManager::stopRefreshTimers(const QString& did)
{
    qDebug() << "Stop refresh timers:" << did;
    auto* session = getSession(did);

    if (!session)
        return;

    session->mBsky->stopAutoRefresh();
    stopNotificationRefreshTimers(did);
}

void SessionManager::startNotificationRefreshTimers(const QString& did, int initialDelayCount)
{
    auto* session = getSession(did);

    if (!session)
        return;

    refreshNotificationCount(did);
    session->mRefreshNotificationInitialDelayTimer.start(initialDelayCount * NOTIFICATION_REFRESH_DELAY);
}

void SessionManager::stopNotificationRefreshTimers(const QString& did)
{
    auto* session = getSession(did);

    if (!session)
        return;

    session->mRefreshNotificationInitialDelayTimer.stop();
    session->mRefreshNotificationTimer.stop();
}

void SessionManager::enableNotificationsNonActiveUsers()
{
    int refreshDelayCount = 1;

    for (const auto& [did, _] : mDidSessionMap)
    {
        if (did != mSkywalker->getUserDid())
            startNotificationRefreshTimers(did, refreshDelayCount++);
    }
}

void SessionManager::disableNotificationsNonActiveUsers()
{
    for (const auto& [did, session] : mDidSessionMap)
    {
        if (did != mSkywalker->getUserDid())
        {
            stopNotificationRefreshTimers(did);
            setUnreadNotificationCount(did, 0);
        }
    }
}

void SessionManager::refreshNotificationCount(const QString& did)
{
    qDebug() << "Refresh notification count:" << did;
    auto* session = getSession(did);

    if (!session)
        return;

    session->mBsky->getUnreadNotificationCount({},
        [this, did](int unread){
            qDebug() << "Unread notification count:" << unread << did;
            setUnreadNotificationCount(did, unread);
        },
        [did](const QString& error, const QString& msg){
            qWarning() << "Failed to get unread notification count:" << error << " - " << msg << "did:" << did;
        });
}

void SessionManager::setUnreadExtraCount(const QString& did, int unread)
{
    auto* session = getSession(did);

    if (!session)
        return;

    int unreadNotificationCount = session->mUnreadNotificationCount - session->mUnreadExtraCount;
    session->mUnreadExtraCount = unread;
    setUnreadNotificationCount(did, unreadNotificationCount);
}

void SessionManager::setUnreadNotificationCount(const QString& did, int unread)
{
    auto* session = getSession(did);

    if (!session)
        return;

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // Do not notify for notifications that were already there when starting.
    const int previousUnread = session->mUnreadNotificationCount - session->mUnreadExtraCount;
    const bool notify = session->mHasUnreadCount && unread > previousUnread;
    session->mHasUnreadCount = true;
#endif

    session->mUnreadNotificationCount = unread + session->mUnreadExtraCount;

    if (session->mNonActiveUser)
        session->mNonActiveUser->setUnreadNotificationCount(unread);
    else if (did == mSkywalker->getUserDid())
        emit activeUserUnreadNotificationCountChanged();

    const int totalUnread = getTotalUnreadNotificationCount();
    emit totalUnreadNotificationCountChanged(totalUnread);

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    if (notify)
        emit newNotificationsReceived(did, unread - previousUnread);
#endif
}

int SessionManager::getUnreadNotificationCount(const QString& did) const
{
    auto* session = getSession(did);
    return session ? session->mUnreadNotificationCount : 0;
}

int SessionManager::getTotalUnreadNotificationCount() const
{
    int unread = 0;

    for (const auto& [_, session] : mDidSessionMap)
        unread += session->mUnreadNotificationCount;

    qDebug() << "Unread:" << unread;
    return unread;
}

int SessionManager::getActiveUserUnreadNotificationCount() const
{
    const auto did = mSkywalker->getUserDid();
    return getUnreadNotificationCount(did);
}

QString SessionManager::guessHostingProvider(const QString& did) const
{
    auto* session = getSession(did);

    if (!session)
        return "";

    const QString& pds = session->mBsky->getPDS();
    const QUrl pdsUrl(pds);
    const QString pdsHost = pdsUrl.host();
    const QStringList hostParts = pdsHost.split('.');

    if (hostParts.size() < 2)
    {
        qWarning() << "Invalid host:" << pds;
        return "";
    }

    return hostParts.sliced(hostParts.size() - 2).join('.');
}

const NonActiveUser::List& SessionManager::getNonActiveNotifications() const
{
    static const NonActiveUser::List EMPTY_LIST;

    const auto did = mSkywalker->getUserDid();

    if (!mUserSettings->getNotificationsForAllAccounts(did))
        return EMPTY_LIST;

    return mNonActiveUsers;
}

NonActiveUser* SessionManager::getNonActiveUserUnexpired(const QString& did) const
{
    auto* session = getSession(did);
    return session ? session->mNonActiveUser.get() : nullptr;
}

ATProto::Client* SessionManager::getActiveUserBskyClient() const
{
    return mSkywalker->getBskyClient();
}

ATProto::Client::SharedPtr SessionManager::getBskyClientFor(const QString& did) const
{
    auto* session = getSession(did);
    return session ? session->mSharedBsky : nullptr;
}

ATProto::Client* SessionManager::getBskyClientRaw(const QString& did) const
{
    auto* session = getSession(did);
    return session ? session->mBsky : nullptr;
}

Skywalker* SessionManager::getSkywalker()
{
    return mSkywalker;
}

void SessionManager::startCacheTimeout()
{
    qDebug() << "Start cache time out";
    mCacheTimer.start(CACHE_TIMEOUT);
}

void SessionManager::stopCacheTimeout()
{
    qDebug() << "Stop cache time out";
    mCacheTimer.stop();
}

void SessionManager::pause()
{
    const QString userDid = mSkywalker->getUserDid();

    for (const auto& [did, session] : mDidSessionMap)
    {
        if (session)
        {
            if (did == userDid || mUserSettings->getNotificationsForAllAccounts(userDid))
                mUserSettings->setOfflineUnread(did, session->mUnreadNotificationCount);
        }
    }

    saveTokens();
}

void SessionManager::resume()
{
    updateTokens();
}

}
