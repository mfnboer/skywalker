// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "skywalker.h"
#include "atmo_rsvp_utils.h"
#include "author_cache.h"
#include "author_feed_model.h"
#include "backlinks.h"
#include "bookmarks.h"
#include "bookmarks_model.h"
#include "chat.h"
#include "community_enums.h"
#include "constellation.h"
#include "content_group_list_model.h"
#include "definitions.h"
#include "draft_orphaned_media_checker.h"
#include "feed_list_model.h"
#include "file_utils.h"
#include "filtered_content_post_feed_model.h"
#include "focus_hashtags.h"
#include "font_downloader.h"
#include "for_you.h"
#include "jni_callback.h"
#include "list_cache.h"
#include <sky_tools/network_holder.h>
#include "oauth_controller.h"
#include "offline_message_checker.h"
#include "ozone_inbox.h"
#include "ozone_report_list_model.h"
#include "ozone_subject_list_model.h"
#include "photo_picker.h"
#include "post_edit_history.h"
#include "post_language_cache.h"
#include "post_thread_cache.h"
#include "post_thread_model.h"
#include "post_versions_feed_model.h"
#include "search_post_feed_model.h"
#include "search_utils.h"
#include "share_utils.h"
#include "shared_image_provider.h"
#include "temp_file_holder.h"
#include "verification_utils.h"
#include <atproto/lib/at_uri.h>
#include <sky_tools/string_utils.h>
#include <QGuiApplication>
#include <QLoggingCategory>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace Skywalker {

using namespace std::chrono_literals;

// There is a trade off: short timeout is fast updating timeline, long timeout
// allows for better reply thread construction as we receive more posts per update.
static constexpr auto TIMELINE_UPDATE_INTERVAL = 91s;

static constexpr int TIMELINE_ADD_PAGE_SIZE = 100;
static constexpr int TIMELINE_GAP_FILL_SIZE = 100;
static constexpr int TIMELINE_SYNC_PAGE_SIZE = 100;
static constexpr int TIMELINE_DELETE_SIZE = 100; // must not be smaller than add/sync
static constexpr int FEED_ADD_PAGE_SIZE = 100;
static constexpr int FEED_GAP_FILL_SIZE = 100;
static constexpr int NOTIFICATIONS_ADD_PAGE_SIZE = 50;
static constexpr int AUTHOR_FEED_ADD_PAGE_SIZE = 100; // Most posts are replies and are filtered
static constexpr int AUTHOR_LIKES_ADD_PAGE_SIZE = 25;
static constexpr int USER_HASHTAG_INDEX_SIZE = 100;
static constexpr int SEEN_HASHTAG_INDEX_SIZE = 500;

Skywalker::Skywalker(QObject* parent) :
    IFeedPager(parent),
    mOzoneInbox(new OzoneInbox(this)),
    mFollowing(this),
    mFollowsActivityStore(mFollowing, this),
    mTimelineHide(this),
    mUserSettings(this),
    mSessionManager(this, this),
    mContentFilterPolicies(this),
    mContentFilter(mUserDid, mContentFilterPolicies, mUserPreferences, &mUserSettings, this),
    mMutedWords(this),
    mFocusHashtags(new FocusHashtags(this)),
    mGraphUtils(this),
    mNotificationListModel(mContentFilter, mMutedWords, &mFollowsActivityStore, mUserDid, this),
    mMentionListModel(mContentFilter, mMutedWords, &mFollowsActivityStore, mUserDid, this),
    mChat(std::make_unique<Chat>(mBsky, mUserDid, mTimelineHide,
                                 mContentFilter, mFollowsActivityStore, this)),
    mUserHashtags(USER_HASHTAG_INDEX_SIZE),
    mSeenHashtags(SEEN_HASHTAG_INDEX_SIZE),
    mFavoriteFeeds(this),
    mAnniversary(mUserDid, mUserSettings, this),
    mTimelineModel(tr("Following"), nullptr, mUserDid, mTimelineHide,
                   mContentFilter, mMutedWords, *mFocusHashtags, mSeenHashtags,
                   mUserPreferences, mUserSettings, mFollowsActivityStore, mBsky, this)
{
    mPlcDirectory = new ATProto::PlcDirectoryClient(NetworkHolder::network(),
                                                    ATProto::PlcDirectoryClient::PLC_DIRECTORY_PRIMARY_HOST,
                                                    ATProto::PlcDirectoryClient::PLC_DIRECTORY_SECONDARY_HOST,
                                                    this);

    mOzoneInbox->setSkywalker(this);
    mGraphUtils.setSkywalker(this);
    mTimelineHide.setSkywalker(this);
    mContentFilterPolicies.setSkywalker(this);
    mTimelineModel.setIsHomeFeed(true);

    connect(mChat.get(), &Chat::settingsFailed, this, [this](QString error){ showStatusMessage(error, QEnums::STATUS_LEVEL_ERROR); });
    connect(&mTimelineUpdateTimer, &QTimer::timeout, this, [this]{ updateTimeline(5, TIMELINE_PREPEND_PAGE_SIZE); });

    connect(&mSessionManager, &SessionManager::activeSessionExpired, this,
        [this](const QString& msg){
            stopRefreshTimers();
            emit sessionExpired(msg);
        });
    connect(&mSessionManager, &SessionManager::totalUnreadNotificationCountChanged, this,
        [this](int unread){ setUnreadNotificationCount(unread); });

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    connect(&mSessionManager, &SessionManager::newNotificationsReceived, this,
        [this](const QString& did, int count){
            mDesktopNotifier.notifyNew(
                mSessionManager.getBskyClientRaw(did),
                count);
        });
#endif

    connect(&mUserSettings, &UserSettings::serviceAppViewChanged, this, &Skywalker::updateServiceAppView);
    connect(&mUserSettings, &UserSettings::serviceChatChanged, this, &Skywalker::updateServiceChat);
    connect(&mUserSettings, &UserSettings::serviceVideoHostChanged, this, &Skywalker::updateServiceVideoHost);
    connect(&mUserSettings, &UserSettings::serviceVideoDidChanged, this, &Skywalker::updateServiceVideoDid);
    connect(&mUserSettings, &UserSettings::serviceModerationChanged, this, &Skywalker::updateServiceModeration);
    connect(&mUserSettings, &UserSettings::globalFeedOrderChanged, this, &Skywalker::updateGlobalFeedOrder);
    connect(&mUserSettings, &UserSettings::contentFilterStatsEnabledChanged, this, & Skywalker::updateContentFilterStats);

    connect(&mContentFilterPolicies, &ListStore::listRemoved, this,
            [this](const QString& uri){ mUserSettings.removeContentLabelPrefList(mUserDid, uri); });

    AuthorCache::instance().setSkywalker(this);
    ListCache::instance().setSkywalker(this);
    PostLanguageCache::instance().setSkywalker(this);
    PostThreadCache::instance().setSkywalker(this);
    OffLineMessageChecker::init(&mUserSettings);

    auto& jniCallbackListener = JNICallbackListener::getInstance();

    connect(&jniCallbackListener, &JNICallbackListener::sharedTextReceived, this,
            [this](const QString& text){
                callWhenRunning([this, text]{ emit sharedTextReceived(text); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::sharedImageReceived, this,
            [this](const QString& contentUri, const QString& text){
                callWhenRunning([this, contentUri, text]{ shareImage(contentUri, text); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::sharedVideoReceived, this,
            [this](const QString& contentUri, const QString& text){
                callWhenRunning([this, contentUri, text]{ shareVideo(contentUri, text); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::sharedDmTextReceived, this,
            [this](const QString& text){
                callWhenRunning([this, text]{ emit sharedDmTextReceived(text); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::showNotifications, this,
            [this]{
                callWhenRunning([this]{ emit showNotifications(); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::showDirectMessages, this,
            [this]{
                callWhenRunning([this]{ emit showDirectMessages(); });
            });

    connect(&jniCallbackListener, &JNICallbackListener::showLink, this,
            [this](const QString& uri){
                callWhenRunning([this, uri]{ emit handleShowLink(uri); });
            });

    auto* app = (QGuiApplication*)QGuiApplication::instance();
    Q_ASSERT(app);

    if (app)
    {
        connect(app, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state){ handleAppStateChange(state); });
    }
    else
    {
        qWarning() << "Failed to get app instance!";
    }

    qDebug() << AppDefinitions::getUserAgentString();
}

Skywalker::Skywalker(const QString& did, ATProto::Client::SharedPtr bsky, QObject* parent) :
    IFeedPager(parent),
    mBsky(bsky),
    mOzoneInbox(new OzoneInbox(this)),
    mUserDid(did),
    mIsActiveUser(false),
    mFollowsActivityStore(mFollowing, this),
    mTimelineHide(this),
    mUserSettings(this),
    mSessionManager(this, this),
    mContentFilterPolicies(this),
    mContentFilter(mUserDid, mContentFilterPolicies, mUserPreferences, &mUserSettings, this),
    mMutedWords(this),
    mFocusHashtags(new FocusHashtags(this)),
    mGraphUtils(this),
    mNotificationListModel(mContentFilter, mMutedWords, &mFollowsActivityStore, mUserDid, this),
    mMentionListModel(mContentFilter, mMutedWords, &mFollowsActivityStore, mUserDid, this),
    mChat(nullptr),
    mUserHashtags(USER_HASHTAG_INDEX_SIZE),
    mSeenHashtags(SEEN_HASHTAG_INDEX_SIZE),
    mFavoriteFeeds(this),
    mAnniversary(mUserDid, mUserSettings, this),
    mTimelineModel(tr("Following"), nullptr, mUserDid, mTimelineHide,
                   mContentFilter, mMutedWords, *mFocusHashtags, mSeenHashtags,
                   mUserPreferences, mUserSettings, mFollowsActivityStore, mBsky, this)
{
    Q_ASSERT(!mUserSettings.getUser(did).isNull());
    mPlcDirectory = new ATProto::PlcDirectoryClient(NetworkHolder::network(),
                                                    ATProto::PlcDirectoryClient::PLC_DIRECTORY_PRIMARY_HOST,
                                                    ATProto::PlcDirectoryClient::PLC_DIRECTORY_SECONDARY_HOST,
                                                    this);

    mOzoneInbox->setSkywalker(this);
    mGraphUtils.setSkywalker(this);
    mTimelineHide.setSkywalker(this);
    mContentFilterPolicies.setSkywalker(this);

    connect(&mUserSettings, &UserSettings::serviceAppViewChanged, this, &Skywalker::updateServiceAppView);
    connect(&mUserSettings, &UserSettings::serviceChatChanged, this, &Skywalker::updateServiceChat);
    connect(&mUserSettings, &UserSettings::serviceVideoHostChanged, this, &Skywalker::updateServiceVideoHost);
    connect(&mUserSettings, &UserSettings::serviceVideoDidChanged, this, &Skywalker::updateServiceVideoDid);
    connect(&mUserSettings, &UserSettings::serviceModerationChanged, this, &Skywalker::updateServiceModeration);
    connect(&mUserSettings, &UserSettings::globalFeedOrderChanged, this, &Skywalker::updateGlobalFeedOrder);
    connect(&mUserSettings, &UserSettings::contentFilterStatsEnabledChanged, this, & Skywalker::updateContentFilterStats);

    // The author and post caches are global. When multiple sessions are used
    // this will be mostly fine. The profiles and post content is good. Only
    // labels may be different as different accounts may have different labeler
    // subscriptions.
    // If we want to change this, we need caches per skywalker instance.
}

Skywalker::~Skywalker()
{
    qDebug() << "Destructor";
    emit deleted();
    saveHashtags();

    const auto& emojiFontSource = FontDownloader::getEmojiFontSource();
    if (emojiFontSource.startsWith("file://"))
        TempFileHolder::instance().remove(emojiFontSource.sliced(7));

    mSessionManager.clear();

    Q_ASSERT(mPostThreadModels.empty());
    Q_ASSERT(mAuthorFeedModels.empty());
    Q_ASSERT(mSearchPostFeedModels.empty());
    Q_ASSERT(mAuthorListModels.empty());
    Q_ASSERT(mListListModels.empty());
    Q_ASSERT(mFeedListModels.empty());
    Q_ASSERT(mStarterPackListModels.empty());
    Q_ASSERT(mContentGroupListModels.empty());
    Q_ASSERT(mNotificationListModels.empty());
    Q_ASSERT(mOzoneReportListModels.empty());
    Q_ASSERT(mOzoneSubjectListModels.empty());
}

Skywalker::Ptr Skywalker::createSkywalker(const QString& did, ATProto::Client::SharedPtr bsky, QObject* parent)
{
    Skywalker::Ptr skywalker(new Skywalker(did, bsky, parent));

    connect(skywalker.get(), &Skywalker::deleted, this, [this, did]{ emit skywalkerDestroyed(did); });
    connect(skywalker.get(), &Skywalker::statusMessage, this, [this](auto did, auto msg, auto level, auto seconds){ emit statusMessage(did, msg, level, seconds); });
    connect(skywalker.get(), &Skywalker::statusClear, this, [this]{ emit statusClear(); });
    connect(skywalker.get(), &Skywalker::postThreadOk, this, [this](auto did, int id, int entryIndex){ emit postThreadOk(did, id, entryIndex); });
    connect(skywalker.get(), &Skywalker::getDetailedProfileOK, this, [this](auto did, auto profile, auto labelPrefsListUri){ emit getDetailedProfileOK(did, profile, labelPrefsListUri); });
    connect(skywalker.get(), &Skywalker::getFeedGeneratorOK, this, [this](auto did, auto generatorView, bool viewPosts){ emit getFeedGeneratorOK(did, generatorView, viewPosts); });
    connect(skywalker.get(), &Skywalker::getStarterPackViewOk, this, [this](auto did, auto starterPack){ emit getStarterPackViewOk(did, starterPack); });

    emit skywalkerCreated(did, skywalker.get());
    return skywalker;
}

void Skywalker::initNonActiveUser()
{
    Q_ASSERT(!mIsActiveUser);
    qDebug() << "Initialize:" << mUserDid;
    initUserProfile();
    getUserPreferences();
}

// NOTE: user can be handle or DID
void Skywalker::loginWithPassword(const QString host, const QString user, QString password,
                                  bool rememberPassword, const QString authFactorToken,
                                  bool setAdvancedSettings, const QString serviceAppView,
                                  const QString serviceChat, const QString serviceVideoHost,
                                  const QString serviceVideoDid, const QString serviceModeration)
{
    qDebug() << "Login with password:" << user << "host:" << host;
    auto xrpc = std::make_unique<Xrpc::Client>(NetworkHolder::network(), host);
    xrpc->setUserAgent(AppDefinitions::getUserAgentString());
    mBsky = std::make_shared<ATProto::Client>(std::move(xrpc), this);

    mBsky->createSession(user, password, StringUtils::makeOptionalString(authFactorToken),
        [this, host, user, password, rememberPassword, setAdvancedSettings,
         serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid, serviceModeration]{
            qDebug() << "Login" << user << "succeeded";
            const auto* session = mBsky->getSession();
            const QString& did = session->mDid;
            updateUser(did, host);
            updateAdvancedSettings(did, setAdvancedSettings, serviceAppView, serviceChat,
                                   serviceVideoHost, serviceVideoDid, serviceModeration);

            mUserSettings.setOAuthEnabled(did, false);
            mUserSettings.saveSession(*session);
            mUserSettings.setRememberPassword(did, rememberPassword); // this calls sync

            if (rememberPassword)
                mUserSettings.savePassword(did, password);

            emit loginOk();

            mSessionManager.insertSession(did, mBsky.get());
            startRefreshTimers();
            mSessionManager.resumeAndRefreshNonActiveUsers();
        },
        [this, host, user, password](const QString& error, const QString& msg){
            qDebug() << "Login" << user << "failed:" << error << " - " << msg;
            mUserSettings.setActiveUserDid({});
            emit loginFailed(error, msg, false, host, user, password);
        });
}

void Skywalker::loginWithOAuth(const QString host, QString handle, const QString& did,
                               bool setAdvancedSettings, const QString serviceAppView,
                               const QString serviceChat, const QString serviceVideoHost,
                               const QString serviceVideoDid, const QString serviceModeration)
{
    qDebug() << "Login with OAuth:" << handle << "did:" << did << "host:" << host;
    const QString user = did.isEmpty() ? handle : did;
    auto xrpc = std::make_unique<Xrpc::Client>(NetworkHolder::network(), host);
    xrpc->setUserAgent(AppDefinitions::getUserAgentString());
    mBsky = std::make_shared<ATProto::Client>(std::move(xrpc), this);

    mBsky->oauthLogin(handle, did, OAuthController::getClientId(), OAuthController::REDIRECT_URL, OAuthController::getScope(),
        [this, host, user, setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost,
         serviceVideoDid, serviceModeration](QUrl redirectUrl, QString dpopKeyAlias)
        {
            qDebug() << "Login" << user << "succeeded, redirectUrl:" << redirectUrl;
            mOAuthController = std::make_unique<OAuthController>();

            const bool started = mOAuthController->start(
                [this, host, user, setAdvancedSettings, serviceAppView, serviceChat,
                 serviceVideoHost, serviceVideoDid, serviceModeration, dpopKeyAlias](QUrl url)
                {
                    loginWithOAuthContinue(url, host, user, setAdvancedSettings, serviceAppView,
                                           serviceChat, serviceVideoHost, serviceVideoDid,
                                           serviceModeration, dpopKeyAlias);
                });

            if (!started)
            {
                emit loginFailed("InternalError", "Could not setup OAuth redirect", true, host, user, "");
                return;
            }

#ifdef Q_OS_ANDROID
            getShareUtils()->openLinkInApp(redirectUrl.toString());
#else
            emit loginOAuthRedirect(redirectUrl, host, user);
#endif
        },
        [this, host, user](const QString& error, const QString& msg){
            qDebug() << "Login" << user << "failed:" << error << " - " << msg;
            mUserSettings.setActiveUserDid({});
            emit loginFailed(error, msg, true, host, user, "");
        });
}

void Skywalker::loginWithOAuthFailed(const QString code, const QString error, const QString host, const QString user)
{
    qWarning() << "Login failed:" << code << "-" << error;
    emit loginFailed(code, error, true, host, user, "");
}

void Skywalker::loginWithOAuthContinue(const QUrl& url, const QString host, const QString user,
                                        bool setAdvancedSettings, const QString serviceAppView,
                                        const QString serviceChat, const QString serviceVideoHost,
                                        const QString serviceVideoDid, const QString serviceModeration,
                                       const QString& dpopKeyAlias)
{
    qDebug() << "Continue login:" << url << "host:" << host << "user:" << user;
    emit loginOAuthContinue();

    mBsky->oauthLoginContinue(url,
        [this, host, setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost,
         serviceVideoDid, serviceModeration, dpopKeyAlias](QString did, QString scope, QString accessToken, QString refreshToken){
            qDebug() << "Got tokens, did:" << did << "scope:" << scope << "access:" << accessToken << "refresh:" << refreshToken;
            mOAuthController.reset();
            const auto* session = mBsky->getSession();
            updateUser(did, host);
            updateAdvancedSettings(did, setAdvancedSettings, serviceAppView, serviceChat,
                                   serviceVideoHost, serviceVideoDid, serviceModeration);

            mUserSettings.setOAuthEnabled(did, true);
            mUserSettings.saveSession(*session);
            mUserSettings.sync();
            mBsky->setOAuthNewTokensCb(mUserSettings.getTokenSetter(did));

#ifdef Q_OS_ANDROID
            mUserSettings.setOAuthDpopKeyAlias(did, dpopKeyAlias);
#else
            Q_UNUSED(dpopKeyAlias);
            const QString path = OAuthController::getKeyStorageFilename(did);
            mBsky->oauthSaveDpopKey(path, OAuthController::getDpopKeyPassPhrase());
#endif
            connect(mBsky->getXrpcClient(), &Xrpc::Client::pdsDpopNonceChanged, this,
                [this, did](const QString nonce){ mUserSettings.setPdsDpopNonce(did, std::move(nonce)); });
            connect(mBsky->getXrpcClient(), &Xrpc::Client::authDpopNonceChanged, this,
                [this, did](const QString nonce){ mUserSettings.setAuthDpopNonce(did, std::move(nonce)); });

            emit loginOk();

            mSessionManager.insertSession(did, mBsky.get());
            startRefreshTimers();
            mSessionManager.resumeAndRefreshNonActiveUsers();
        },
        [this, host, user](const QString& error, const QString& msg){
            qDebug() << "Login" << user << "failed:" << error << " - " << msg;
            mOAuthController.reset();
            mUserSettings.setActiveUserDid({});
            emit loginFailed(error, msg, true, host, user, "");
        });
}

void Skywalker::updateAdvancedSettings(const QString& did,
                                       bool setAdvancedSettings, const QString& serviceAppView,
                                       const QString& serviceChat, const QString& serviceVideoHost,
                                       const QString& serviceVideoDid, const QString& serviceModeration)
{
    if (setAdvancedSettings)
    {
        // These settings will trigger updates on mBsky
        mUserSettings.setServiceAppView(did, serviceAppView);
        mUserSettings.setServiceChat(did, serviceChat);
        mUserSettings.setServiceVideoHost(did, serviceVideoHost);
        mUserSettings.setServiceVideoDid(did, serviceVideoDid);
        mUserSettings.setServiceModeration(did, serviceModeration);
    }
    else
    {
        mBsky->setServiceAppView(mUserSettings.getServiceAppView(did));
        mBsky->setServiceChat(mUserSettings.getServiceChat(did));
        mBsky->setServiceHostVideo(mUserSettings.getServiceVideoHost(did));
        mBsky->setServiceDidVideo(mUserSettings.getServiceVideoDid(did));
        mBsky->setServiceModeration(mUserSettings.getServiceModeration(did));
    }
}

bool Skywalker::autoLogin()
{
    qDebug() << "Auto login";
    const QString did = mUserSettings.getActiveUserDid();

    if (did.isEmpty())
    {
        qDebug() << "No active user";
        return false;
    }

    if (mUserSettings.getOAuthEnabled(did))
    {
        qDebug() << "OAuth enabled";
        return false;
    }

    if (!mUserSettings.getRememberPassword(did))
    {
        qDebug() << "Remember password not enabled";
        return false;
    }

    ATProto::ComATProtoServer::Session session = mUserSettings.getSession(did);

    if (session.mEmailAuthFactor)
    {
        qDebug() << "2FA active";
        return false;
    }

    const QString host = mUserSettings.getHost(did);
    mUserSettings.getPasswordAsync(did, [this, did, host](const QString& password, const QString& error) {
        if (!error.isEmpty())
        {
            emit loginFailed("PasswordStorageError", error, false, host, did, {});
            return;
        }

        loginWithPassword(host, did, password, true, {});
    });
    return true;
}

bool Skywalker::resumeAndRefreshSession()
{
    qDebug() << "Resume and refresh session";
    const auto session = getSavedSession();

    if (!session)
    {
        qDebug() << "No saved session";
        return false;
    }

    qDebug() << "Session:" << session->mDid << session->mAccessJwt << session->mRefreshJwt;

    const auto pdsDpopNonce = mUserSettings.getPdsDpopNonce(session->mDid);
    auto xrpc = std::make_unique<Xrpc::Client>(NetworkHolder::network(), "", pdsDpopNonce);
    xrpc->setUserAgent(AppDefinitions::getUserAgentString());
    xrpc->setOAuthNewTokensCb(mUserSettings.getTokenSetter(session->mDid));

    connect(xrpc.get(), &Xrpc::Client::pdsDpopNonceChanged, this,
        [this, did=session->mDid](const QString nonce){ mUserSettings.setPdsDpopNonce(did, std::move(nonce)); });
    connect(xrpc.get(), &Xrpc::Client::authDpopNonceChanged, this,
        [this, did=session->mDid](const QString nonce){ mUserSettings.setAuthDpopNonce(did, std::move(nonce)); });

    mBsky = std::make_shared<ATProto::Client>(std::move(xrpc), this);
    mBsky->setServiceAppView(mUserSettings.getServiceAppView(session->mDid));
    mBsky->setServiceChat(mUserSettings.getServiceChat(session->mDid));
    mBsky->setServiceHostVideo(mUserSettings.getServiceVideoHost(session->mDid));
    mBsky->setServiceDidVideo(mUserSettings.getServiceVideoDid(session->mDid));
    mBsky->setServiceModeration(mUserSettings.getServiceModeration(session->mDid));

    // User DID must be set before inserting sessions in the session manager
    mUserDid = session->mDid;
    mSessionManager.insertSession(session->mDid, mBsky.get());

    mSessionManager.resumeAndRefreshSession(mBsky.get(), *session, 0,
        [this]{
            qDebug() << "Session resumed";
            startRefreshTimers();
            mSessionManager.resumeAndRefreshNonActiveUsers();
            emit resumeSessionOk();
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "Session could not be resumed:" << error << " - " << msg;
            mUserDid.clear();
            emit resumeSessionFailed(msg);
        });

    return true;
}

void Skywalker::deleteSession()
{
    Q_ASSERT(mBsky);
    qDebug() << "Delete session";
    auto* session = mBsky->getSession();

    if (!session)
    {
        qWarning() << "No session to delete";
        return;
    }

    const QString did = session->mDid;

    mBsky->deleteSession(
        [this, did]{
            qDebug() << "Session deleted:" << did;
            mUserSettings.clearTokens(did);
            emit sessionDeleted();
        },
        [this, did](const QString& error, const QString& msg){
            qDebug() << "Session could not be deleted:" << did << error << " - " << msg;
            mUserSettings.clearTokens(did);
            mBsky->clearSession();
            emit sessionDeleted();
        });
}

void Skywalker::switchUser(const QString& did)
{
    qDebug() << "Switch to user:" << did;
    mUserDid = did;
    mUserSettings.setActiveUserDid(did);
}

void Skywalker::startTimelineAutoUpdate()
{
    qDebug() << "Start timeline auto update";
    mTimelineUpdateTimer.start(TIMELINE_UPDATE_INTERVAL);
}

void Skywalker::stopTimelineAutoUpdate()
{
    qDebug() << "Stop timeline auto update";
    mTimelineUpdateTimer.stop();
}

void Skywalker::startRefreshTimers()
{
    qDebug() << "Refresh timers started";

    Q_ASSERT(mBsky);
    mSessionManager.startRefreshTimers();
    mGraphUtils.startExpiryCheckTimer();
    mOzoneInbox->startRefreshTimers();
}

void Skywalker::stopRefreshTimers()
{
    qDebug() << "Refresh timers stopped";
    mSessionManager.stopRefreshTimers();
    mGraphUtils.stopExpiryCheckTimer();
    mOzoneInbox->stopRefreshTimers();
}

void Skywalker::initUserProfile()
{
    Q_ASSERT(mBsky);
    const auto* session = mBsky->getSession();
    Q_ASSERT(session);
    qDebug() << "Init user profile, handle:" << session->mHandle << "did:" << session->mDid;

    mBsky->getProfile(session->mDid,
        [this](auto profile){
            qDebug() << "Initialized user profile:" << mUserProfile.getHandle();
            mUserProfile = Profile(profile);
        },
        [this, did=session->mDid](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            auto profile = mUserSettings.getUser(did);
            mUserProfile = Profile(profile.getDid(), profile.getHandle(), profile.getDisplayName(),
                                   profile.getAvatarUrl());
        });
}

void Skywalker::getUserProfileAndFollows()
{
    Q_ASSERT(mBsky);
    const auto* session = mBsky->getSession();
    Q_ASSERT(session);
    qDebug() << "Get user profile, handle:" << session->mHandle << "did:" << session->mDid;

    mBsky->getProfile(session->mDid,
        [this](auto profile){
            signalGetUserProfileOk(profile);
        },
        [this](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            emit getUserProfileFailed(msg);
        });
}

void Skywalker::signalGetUserProfileOk(ATProto::AppBskyActor::ProfileViewDetailed::SharedPtr user)
{
    qDebug() << "Got user:" << user->mHandle;
    AuthorCache::instance().setUser(BasicProfile(user));
    mUserSettings.saveDisplayName(mUserDid, user->mDisplayName.value_or(""));
    const auto avatar = user->mAvatar ? *user->mAvatar : QString();
    mUserSettings.saveAvatar(mUserDid, avatar);
    mLoggedOutVisibility = ATProto::ProfileMaster::getLoggedOutVisibility(*user);
    mUserProfile = Profile(user);

    emit userChanged();
    emit getUserProfileOK();
    setAnniversaryDate();
    mOzoneInbox->updateUserAccountStatus();
}

void Skywalker::getUserPreferences()
{
    Q_ASSERT(mBsky);
    qDebug() << "Get user preferences:" << mUserDid;

    mBsky->getPreferences(
        [this](auto prefs){
            mUserPreferences = prefs;
            emit hideVerificationBadgesChanged();
            updateFavoriteFeeds();
            initLabelers();
            loadLabelSettings();

            if (mChat)
                mChat->initSettings();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            emit getUserPreferencesFailed(msg);
        });
}

void Skywalker::updateFavoriteFeeds()
{
    qDebug() << "Update favorite feeds";
    const auto searchFeeds = mUserSettings.getPinnedSearchFeeds(mUserDid);
    const auto& savedFeedsPref = mUserPreferences.getSavedFeedsPref();
    const auto& savedFeedsPrefV2 = mUserPreferences.getSavedFeedsPrefV2();
    mFavoriteFeeds.init(searchFeeds, savedFeedsPref, savedFeedsPrefV2);
}

void Skywalker::saveFavoriteFeeds()
{
    qDebug() << "Save favorite feeds";
    auto prefs = mUserPreferences;
    mFavoriteFeeds.saveTo(prefs, mUserSettings);
    saveUserPreferences(prefs);
}

void Skywalker::loadMutedWords()
{
    mMutedWords.load(mUserPreferences);

    if (mMutedWords.legacyLoad(&mUserSettings))
    {
        qDebug() << "Migrate locally stored muted words to bsky";
        saveMutedWords([this, did=mUserDid]{ mUserSettings.removeMutedWords(did); });
    }
    else
    {
        // There were no muted words stored locally, but the user setting keys may
        // be stored. Remove those.
        mUserSettings.removeMutedWords(mUserDid);
    }
}

void Skywalker::saveMutedWords(std::function<void()> okCb)
{
    if (!mMutedWords.isDirty())
        return;

    qDebug() << "Save muted words";
    auto prefs = mUserPreferences;
    mMutedWords.save(prefs);
    saveUserPreferences(prefs, okCb);
}

void Skywalker::loadHashtags()
{
    qDebug() << "Load hashtags";

    mUserHashtags.clear();
    mUserHashtags.insert(mUserSettings.getUserHashtags(mUserDid));
    mUserHashtags.setDirty(false);

    mSeenHashtags.clear();
    mSeenHashtags.insert(mUserSettings.getSeenHashtags());
    mSeenHashtags.setDirty(false);
}

void Skywalker::saveHashtags()
{
    qDebug() << "Save hashtags";

    if (mUserHashtags.isDirty())
    {
        mUserSettings.setUserHashtags(mUserDid, mUserHashtags.getAllHashtags());
        mUserHashtags.setDirty(false);
    }

    if (mSeenHashtags.isDirty())
    {
        mUserSettings.setSeenHashtags(mSeenHashtags.getAllHashtags());
        mSeenHashtags.setDirty(false);
    }
}

void Skywalker::saveUserPreferences(const ATProto::UserPreferences& prefs, std::function<void()> okCb)
{
    Q_ASSERT(mBsky);
    qDebug() << "Save user preferences";

    mBsky->putPreferences(prefs,
        [this, prefs, okCb]{
            qDebug() << "saveUserPreferences ok";
            const bool oldHideBadges = mUserPreferences.getVerificationPrefs().mHideBadges;
            mUserPreferences = prefs;

            if (mUserPreferences.getVerificationPrefs().mHideBadges != oldHideBadges)
                emit hideVerificationBadgesChanged();

            if (okCb)
                okCb();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "saveUserPreferences failed:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::loadTimelineHide()
{
    qDebug() << "Load timeline hide lists";
    const QStringList listUris = mUserSettings.getHideLists(mUserDid);
    loadTimelineHide(listUris);
}

void Skywalker::loadTimelineHide(QStringList uris)
{
    Q_ASSERT(mBsky);
    if (uris.empty())
    {
        loadContentFilterPolicies();
        return;
    }

    const QString uri = uris.back();
    uris.pop_back();

    mTimelineHide.loadList(uri,
        [this, uri, uris]{
            qDebug() << "Loaded:" << uri;
            loadTimelineHide(uris);
        },
        [this, uri, uris](const QString& error, const QString& msg){
            if (ATProto::ATProtoErrorMsg::isListNotFound(error))
            {
                qDebug() << "Hide list not found:" << uri << error << " - " << msg;

                // The list is probbaly deleted through another interface. Remove from settings.
                QStringList listUris = mUserSettings.getHideLists(mUserDid);
                listUris.removeOne(uri);
                mUserSettings.setHideLists(mUserDid, listUris);

                loadTimelineHide(uris);
            }
            else
            {
                qWarning() << "Failed:" << error << " - " << msg;
                emit getUserPreferencesFailed(tr("Failed to load hide list %1 : %2").arg(uri, msg));
            }
        });
}

void Skywalker::loadContentFilterPolicies()
{
    qDebug() << "Load content filter policy lists";
    const QStringList listUris = mUserSettings.getContentLabelPrefListUris(mUserDid);
    loadContentFilterPolicies(listUris);
}

void Skywalker::loadContentFilterPolicies(QStringList uris)
{
    Q_ASSERT(mBsky);
    if (uris.empty())
    {
        qDebug() << "All lists for content filter policies loaded";
        mContentFilter.initListPrefs();
        emit getUserPreferencesOK();
        return;
    }

    const QString uri = uris.back();
    uris.pop_back();

    if (uri == FOLLOWING_LIST_URI)
    {
        qDebug() << "Skip following list";
        loadContentFilterPolicies(uris);
        return;
    }

    mContentFilterPolicies.loadList(uri,
        [this, uri, uris]{
            qDebug() << "Loaded:" << uri;
            loadContentFilterPolicies(uris);
        },
        [this, uri, uris](const QString& error, const QString& msg){
            if (ATProto::ATProtoErrorMsg::isListNotFound(error))
            {
                qDebug() << "Content filter policy list not found:" << uri << error << " - " << msg;

                // The list is probbaly deleted through another interface. Remove from settings.
                mUserSettings.removeContentLabelPrefList(mUserDid, uri);

                loadContentFilterPolicies(uris);
            }
            else
            {
                qWarning() << "Failed:" << error << " - " << msg;
                emit getUserPreferencesFailed(tr("Failed to load hide list %1 : %2").arg(uri, msg));
            }
        });
}

void Skywalker::loadTrustedVerifiers()
{
    Q_ASSERT(mBsky);

    if (!mIsActiveUser)
    {
        qDebug() << "No acitve user";
        loadMutedReposts();
        return;
    }

    mGraphUtils.findTrustedVerifiersList(
        [this](const QString& uri, const QString&){
            loadTrustedVerifiersContinue(uri);
        },
        [this](const QString& error, const QString& msg){
            handleTrustedVerifiersError(error, msg);
        });
}

void Skywalker::loadTrustedVerifiersContinue(const QString& uri)
{
    qDebug() << "Load trusted verifiers:" << uri;

    mBsky->getList(uri, VerificationUtils::MAX_VERIFIERS, {},
        [this, uri](auto output){
            auto* verificationUtils = getVerificationUtils();
            verificationUtils->setListUri(uri);

            for (const auto& item : output->mItems)
                verificationUtils->addVerifier(item->mSubject->mDid, item->mUri);

            verificationUtils->loadCache();
            loadMutedReposts();
        },
        [this](const QString& error, const QString& msg){
            handleTrustedVerifiersError(error, msg);
        });
}

void Skywalker::handleTrustedVerifiersError(const QString& error, const QString& msg)
{
    if (ATProto::ATProtoErrorMsg::isListNotFound(error))
    {
        qDebug() << "No trusted verifiers list:" << error << " - " << msg;
        const QString& pds = mBsky->getPDS();

        if (pds.endsWith(EUROSKY_DOMAN))
        {
            qDebug() << "Eurosky user:" << mUserDid;
            const BasicProfile profile(EUROSKY_DID, EUROSKY_HANDLE, EUROSKY_NAME, "");
            mGraphUtils.addTrustedVerifier(profile);
        }

        loadMutedReposts();
    }
    else
    {
        qWarning() << "loadTrustedVerifiers failed:" << error << " - " << msg;
        emit getUserPreferencesFailed(tr("Failed to load trusted verifiers: %1").arg(msg));
    }
}

void Skywalker::loadMutedReposts()
{
    Q_ASSERT(mBsky);

    if (!mIsActiveUser)
    {
        qDebug() << "Do not load muted repost, not timelineHide lists for other users than the active user";
        loadContentFilterPolicies();
        return;
    }

    mGraphUtils.findMutedRepostsList(
        [this](const QString& uri, const QString&){
            loadMutedRepostsContinue(uri);
        },
        [this](const QString& error, const QString& msg){
            handleLoadMutedRepostsError(error, msg);
        });
}

void Skywalker::loadMutedRepostsContinue(const QString& uri, int maxPages, const QString& cursor)
{
    qDebug() << "Load muted reposts:" << uri << "maxPages:" << maxPages << "cursor:" << cursor;
    mMutedReposts.setListUri(uri);

    if (maxPages <= 0)
    {
        qWarning() << "Max pages reached";

        emit statusMessage(mUserDid, tr("Too many muted reposts!"), QEnums::STATUS_LEVEL_ERROR);

        // Either their are too many muted reposts, or the cursor got in a loop.
        // We signal OK as there is no way out of this situation without starting
        // up the app.
        loadTimelineHide();
        return;
    }

    mBsky->getList(uri, 100, StringUtils::makeOptionalString(cursor),
        [this, uri, maxPages](auto output){
            mMutedReposts.setListCreated(true);

            for (const auto& item : output->mItems)
            {
                const BasicProfile profile(item->mSubject);
                mMutedReposts.add(profile, item->mUri);
            }

            if (output->mCursor)
                loadMutedRepostsContinue(uri, maxPages - 1, *output->mCursor);
            else
                loadTimelineHide();
        },
        [this](const QString& error, const QString& msg){
            handleLoadMutedRepostsError(error, msg);
        });
}

void Skywalker::handleLoadMutedRepostsError(const QString& error, const QString& msg)
{
    mMutedReposts.setListCreated(false);

    if (ATProto::ATProtoErrorMsg::isListNotFound(error))
    {
        qDebug() << "No muted reposts list:" << error << " - " << msg;
        loadTimelineHide();
    }
    else
    {
        qWarning() << "loadMutedReposts failed:" << error << " - " << msg;
        mMutedReposts.setListInitFailed(true);
        emit getUserPreferencesFailed(tr("Failed to load muted reposts: %1").arg(msg));
    }
}

void Skywalker::initLabelers()
{
    Q_ASSERT(mBsky);
    const auto& dids = mContentFilter.getSubscribedLabelerDids();

    if (mBsky->setLabelerDids(dids))
        emit mContentFilter.subscribedLabelersChanged();
}

void Skywalker::loadLabelSettings()
{
    Q_ASSERT(mBsky);
    qDebug() << "Load label settings";

    // The fixed labaler is always included as the Bluesky app has it always enabled and we
    // don't want to erase the label preferences for a fixed labeler.
    std::unordered_set<QString> labelerDids = mContentFilter.getSubscribedLabelerDids(true);
    std::vector<QString> dids(labelerDids.begin(), labelerDids.end());

    if (dids.empty())
    {
        qDebug() << "No labelers";
        loadTrustedVerifiers();
        return;
    }

    mBsky->getServices(dids, true,
        [this, labelerDids](ATProto::AppBskyLabeler::GetServicesOutput::SharedPtr output){
            auto remainingDids = labelerDids;
            std::unordered_map<QString, BasicProfile> labelerProfiles;

            for (const auto& v : output->mViews)
            {
                if (!ATProto::holdsNonNull<ATProto::AppBskyLabeler::LabelerViewDetailed::SharedPtr>(v))
                {
                    qWarning() << "Invalid view type:" << v.index();
                    emit getUserPreferencesFailed(tr("Failed to get labelers: %1").arg("invalid view type"));
                    return;
                }

                const LabelerViewDetailed view(std::get<ATProto::AppBskyLabeler::LabelerViewDetailed::SharedPtr>(v));
                const auto& policies = view.getPolicies();
                const auto& groupMap = policies.getLabelContentGroupMap();
                const auto creator = view.getCreator();
                const auto& did = creator.getDid();
                qDebug() << "Add label policies for:" << did << view.getCreator().getHandle();
                mContentFilter.addContentGroupMap(did, groupMap);
                remainingDids.erase(did);
                labelerProfiles[did] = view.getCreator();
            }

            if (!remainingDids.empty())
            {
                qWarning() << "Remove subscriptions for non-existing labelers";
                removeLabelerSubscriptions(remainingDids);
            }

            if (mUserSettings.getNewLabelNotifications(mUserDid))
            {
                const int notificationCount = mNotificationListModel.addNewLabelsNotifications(labelerProfiles);
                mSessionManager.setUnreadExtraCount(mUserDid, notificationCount);
            }
            else
            {
                mContentFilter.saveAllNewLabelIdsToSettings();
            }

            loadTrustedVerifiers();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "initLabelSettings failed:" << error << " - " << msg;
            emit getUserPreferencesFailed(tr("Failed to get labelers: %1").arg(error));
        });
}

void Skywalker::removeLabelerSubscriptions(const std::unordered_set<QString>& dids)
{
    auto userPrefs = mUserPreferences;
    auto labelersPref = userPrefs.getLabelersPref();

    for (const auto& did : dids)
    {
        qWarning() << "Labeler not found:" << did;
        ATProto::AppBskyActor::LabelerPrefItem item;
        item.mDid = did;
        labelersPref.mLabelers.erase(item);
        mUserSettings.removeLabels(mUserDid, did);
    }

    userPrefs.setLabelersPref(labelersPref);
    saveUserPreferences(userPrefs, [this]{ initLabelers(); });
}

void Skywalker::dataMigration()
{
    // Here data migration functions to be executed at startup can be called.
    // dataMigrationStatus can be called to show status during startup.

    if (mGraphUtils.migrateMutedRepostsToBsky([this]{ emit dataMigrationDone(); }))
        emit dataMigrationStatus(tr("Migrating muted reposts"));
    else
        emit dataMigrationDone();
}

void Skywalker::syncTimeline()
{
    mTimelineModel.setContentFilterStatsEnabled(mUserSettings.getContentFilterStatsEnabled());
    mTimelineModel.setReverseFeed(mUserSettings.getReverseTimeline(mUserDid));
    const auto timestamp = mUserSettings.getSyncTimestamp(mUserDid);

    if (!timestamp.isValid() || !mUserSettings.getRewindToLastSeenPost(mUserDid))
    {
        qDebug() << "Do not rewind timeline";
        getTimeline(TIMELINE_SYNC_PAGE_SIZE);
        finishTimelineSync(-1);
        return;
    }

    // Instant restore does not work well if there are no newer posts saved
    // then the restore points. Timline must still be loaded then, and ListView
    // positioning is when entries get prepended before the timeline that was saved.
    // if (restoreSyncTimelineState())
    // {
    //     finishTimelineSync(mSyncPostIndex);
    //     return;
    // }

    const int maxPages = mUserSettings.getMaxRewindPages();
    emit timelineSyncStart(maxPages, timestamp);
    const auto cid = mUserSettings.getSyncCid(mUserDid);
    syncTimeline(timestamp, cid, maxPages);
}

void Skywalker::syncListFeed(int modelId)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->getFeedType() != QEnums::FEED_LIST)
        return;

    if (!mUserSettings.mustSyncFeed(mUserDid, model->getFeedUri()))
    {
        getListFeed(modelId);
        return;
    }

    const auto timestamp = mUserSettings.getFeedSyncTimestamp(mUserDid, model->getFeedUri());

    if (!timestamp.isValid())
    {
        qDebug() << "Do not rewind list feed:" << model->getFeedName();
        getListFeed(modelId);
        return;
    }

    const int maxPages = mUserSettings.getMaxRewindPages();
    const auto cid = mUserSettings.getFeedSyncCid(mUserDid, model->getFeedUri());
    syncListFeed(modelId, timestamp, cid, maxPages);
}

void Skywalker::syncFeed(int modelId)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->getFeedType() != QEnums::FEED_GENERATOR)
        return;

    if (!mUserSettings.mustSyncFeed(mUserDid, model->getFeedUri()))
    {
        getFeed(modelId);
        return;
    }

    const auto timestamp = mUserSettings.getFeedSyncTimestamp(mUserDid, model->getFeedUri());
    qDebug() << "Sync feed:" << model->getFeedName() << "uri:" << model->getFeedUri() << timestamp;

    if (!timestamp.isValid())
    {
        qDebug() << "Do not rewind feed:" << model->getFeedName();
        getFeed(modelId);
        return;
    }

    const int maxPages = mUserSettings.getMaxRewindPages();
    const auto cid = mUserSettings.getFeedSyncCid(mUserDid, model->getFeedUri());
    syncFeed(modelId, timestamp, cid, maxPages);
}

void Skywalker::syncTimeline(QDateTime tillTimestamp, const QString& cid, int maxPages, const QString& cursor)
{
    Q_ASSERT(mBsky);
    Q_ASSERT(tillTimestamp.isValid());
    qInfo() << "Sync timeline:" << tillTimestamp << "max pages:" << maxPages;

    if (isGetTimelineInProgress())
    {
        qInfo() << "Get timeline still in progress";
        return;
    }

    setGetTimelineInProgress(true);
    mBsky->getTimeline(TIMELINE_SYNC_PAGE_SIZE, StringUtils::makeOptionalString(cursor), {},
        [this, tillTimestamp, cid, maxPages, cursor](auto feed){
            setGetTimelineInProgress(false);
            processSyncPage(std::move(feed), mTimelineModel, tillTimestamp, cid, maxPages, cursor, false,
                [this, tillTimestamp, cid, maxPages](const QString& newCursor){
                    if (!newCursor.isEmpty())
                        syncTimeline(tillTimestamp, cid, maxPages - 1, newCursor);
                });
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "syncTimeline FAILED:" << error << " - " << msg;
            setGetTimelineInProgress(false);
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
            finishTimelineSyncFailed();
        }
        );
}

bool Skywalker::syncPageHasNewPosts(const ATProto::AppBskyFeed::OutputFeed::SharedPtr& feed, const PostFeedModel& model) const
{
    if (!model.empty() && !feed->mFeed.empty())
    {
        const auto& firstPost = model.firstPost();

        if (firstPost.getCid() == feed->mFeed.front()->mPost->mCid)
        {
            // If the first posts are identical then no new search results are available.
            // It could be that the first post got filtered out from the model. In that case
            // the feed will still be process. No harm done.
            qDebug() << "Identical first posts:" << model.getFeedName() << "cid:" << firstPost.getCid();
            return false;
        }
    }

    return true;
}

void Skywalker::processSyncPage(ATProto::AppBskyFeed::OutputFeed::SharedPtr feed,
                                PostFeedModel& model, QDateTime tillTimestamp, const QString& cid,
                                int maxPages, const QString& cursor, bool chronoCheck,
                                const SyncPageProcessedCb& syncPageProcessedCb)
{
    if (cursor.isEmpty())
    {
        if (syncPageHasNewPosts(feed, model))
        {
            model.setFeed(std::move(feed),
                [this, &model, tillTimestamp, cid, maxPages, cursor, chronoCheck, syncPageProcessedCb](int){
                    processSyncPageContinue(model, tillTimestamp, cid, maxPages, cursor,
                                            chronoCheck, syncPageProcessedCb);
                });
        }
        else
        {
            processSyncPageContinue(model, tillTimestamp, cid, maxPages, cursor,
                                    chronoCheck, syncPageProcessedCb);
        }
    }
    else
    {
        model.addFeed(std::move(feed),
            [this, &model, tillTimestamp, cid, maxPages, cursor, chronoCheck, syncPageProcessedCb](int){
                processSyncPageContinue(model, tillTimestamp, cid, maxPages, cursor,
                                        chronoCheck, syncPageProcessedCb);
            });
    }
}

void Skywalker::processSyncPageContinue(PostFeedModel& model,
                                        QDateTime tillTimestamp, const QString& cid, int maxPages,
                                        const QString& cursor, bool chronoCheck,
                                        const SyncPageProcessedCb& syncPageProcessedCb)
{
    if (model.isHomeFeed())
        setGetTimelineInProgress(false);
    else
        model.setGetFeedInProgress(false);

    // We only do a chrono check on feeds that are not guaranteed to be chronological.
    // Timeline and list feeds should be chronological. There can be minor deviations, but
    // the do not seem to break the syncrhonization in a major way.
    if (chronoCheck && !model.isChronological())
    {
        if (model.isHomeFeed())
            finishTimelineSyncFailed();
        else
            finishFeedSyncFailed(model.getModelId());

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    AbstractPostFeedModel* viewModel = nullptr;

    if (model.isHomeFeed())
    {
        viewModel = &model;
    }
    else
    {
        const auto contentMode = mUserSettings.getFeedViewMode(mUserDid, model.getFeedUri());
        viewModel = &model.getViewModel(contentMode);
    }

    Q_ASSERT(viewModel);
    const auto lastTimestamp = viewModel->lastTimestamp();

    if (lastTimestamp.isNull())
    {
        qWarning() << "Feed is empty";

        if (model.isHomeFeed())
            finishTimelineSyncFailed();
        else
            finishFeedSyncFailed(model.getModelId());

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (lastTimestamp < tillTimestamp)
    {
        const auto index = viewModel->findTimestamp(tillTimestamp, cid);
        qDebug() << "Feed synced, last timestamp:" << lastTimestamp << "index:"
                 << index << "feed size:" << viewModel->rowCount()
                 << "pages left:" << maxPages;

        Q_ASSERT(index >= 0);
        const auto& post = viewModel->getPost(index);
        qDebug() << post.getTimelineTimestamp() << post.getText();

        if (model.isHomeFeed())
            finishTimelineSync(index);
        else
            finishFeedSync(model.getModelId(), index);

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (maxPages == 1)
    {
        qDebug() << "Max pages loaded:" << viewModel->getFeedName() << ", failed to sync till:" << tillTimestamp << "last:" << lastTimestamp;

        if (model.isHomeFeed())
            finishTimelineSync(model.lastRowIndex());
        else
            finishFeedSync(model.getModelId(), viewModel->lastRowIndex());

        model.setFeedSyncWarning(
            tr("Maximum rewind size reached.<br>Cannot rewind '%1' till: %2").arg(
                viewModel->getFeedName(), tillTimestamp.toLocalTime().toString()));

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    const QString& newCursor = model.getLastCursor();

    if (newCursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";

        if (model.isHomeFeed())
            finishTimelineSync(mTimelineModel.lastRowIndex());
        else {
            finishFeedSync(model.getModelId(), viewModel->lastRowIndex());
        }

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (newCursor == cursor)
    {
        qWarning() << "New cursor:" << newCursor << "is same as previous:" << cursor;
        qDebug() << "Failed to sync till:" << tillTimestamp << "last:" << lastTimestamp;

        if (model.isHomeFeed())
            finishTimelineSync(mTimelineModel.lastRowIndex());
        else
            finishFeedSync(model.getModelId(), viewModel->lastRowIndex());

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    qDebug() << "Last timestamp:" << lastTimestamp;

    if (model.isHomeFeed())
        emit timelineSyncProgress(maxPages - 1, lastTimestamp);
    else
        emit feedSyncProgress(model.getModelId(), maxPages - 1, lastTimestamp);

    if (syncPageProcessedCb)
        syncPageProcessedCb(newCursor);
}

void Skywalker::handlePendingIntent()
{
    // Now we can handle pending intent (content share).
    // If there is any, then this will open the post composition page. This should
    // only been done when the startup sequence in the GUI is finished.
    JNICallbackListener::handlePendingIntent();
}

void Skywalker::finishTimelineSync(int index)
{
    qDebug() << "Timeline synced";
    mTimelineSynced = true;

    // Inform the GUI about the timeline sync.
    // This will show the timeline to the user.
    const int offsetY = mUserSettings.getSyncOffsetY(mUserDid);
    emit timelineSyncOK(index, offsetY);
    OffLineMessageChecker::checkNotificationPermission();

    checkAnniversary();
    checkDraftOrphanedMedia();
}

void Skywalker::finishTimelineSyncFailed()
{
    qWarning() << "Timeline sync failed";
    emit timelineSyncFailed();
    OffLineMessageChecker::checkNotificationPermission();
}

void Skywalker::syncListFeed(int modelId, QDateTime tillTimestamp, const QString& cid, int maxPages, const QString& cursor)
{
    Q_ASSERT(mBsky);
    Q_ASSERT(tillTimestamp.isValid());
    qInfo() << "Sync list feed:" << tillTimestamp << "max pages:" << maxPages;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& listUri = model->getListView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);

    if (cursor.isEmpty())
        emit feedSyncStart(modelId, maxPages, tillTimestamp);

    mBsky->getListFeed(listUri, TIMELINE_SYNC_PAGE_SIZE, StringUtils::makeOptionalString(cursor), {}, langs,
        [this, modelId, tillTimestamp, cid, maxPages, cursor](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            processSyncPage(std::move(feed), *model, tillTimestamp, cid, maxPages, cursor, false,
                [this, modelId, tillTimestamp, cid, maxPages](const QString& newCursor){
                    if (!newCursor.isEmpty())
                        syncListFeed(modelId, tillTimestamp, cid, maxPages - 1, newCursor);
                });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "Sync list feed FAILED:" << error << " - " << msg;

            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }

            finishFeedSyncFailed(modelId);
    });
}

void Skywalker::syncFeed(int modelId, QDateTime tillTimestamp, const QString& cid, int maxPages, const QString& cursor)
{
    Q_ASSERT(mBsky);
    Q_ASSERT(tillTimestamp.isValid());
    qInfo() << "Sync feed:" << tillTimestamp << "max pages:" << maxPages;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& feedUri = model->getGeneratorView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);

    if (cursor.isEmpty())
        emit feedSyncStart(modelId, maxPages, tillTimestamp);

    mBsky->getFeed(feedUri, TIMELINE_SYNC_PAGE_SIZE, StringUtils::makeOptionalString(cursor), langs,
        [this, modelId, tillTimestamp, cid, maxPages, cursor](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);

            processSyncPage(std::move(feed), *model, tillTimestamp, cid, maxPages, cursor, true,
                [this, modelId, tillTimestamp, cid, maxPages](const QString& newCursor){
                    auto* model = getPostFeedModel(modelId);

                    if (!model)
                    {
                        qWarning() << "Model does not exist:" << modelId;
                        return;
                    }

                    if (!model->isChronological())
                    {
                        const QString& feedName = model->getFeedName();
                        qWarning() << feedName << "cannot sync, not chronological";

                        // Disable sync'ing. Non-chronological feeds cannot be rewound reliably.
                        mUserSettings.removeSyncFeed(mUserDid, model->getGeneratorView().getUri());

                        finishFeedSyncFailed(model->getModelId());

                        emit statusMessage(mUserDid,
                            tr("Failed to rewind feed '%1'. Feed is not chronological.").arg(feedName),
                            QEnums::STATUS_LEVEL_ERROR);

                        return;
                    }

                    if (!newCursor.isEmpty())
                        syncFeed(modelId, tillTimestamp, cid, maxPages - 1, newCursor);
                });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "Sync feed FAILED:" << error << " - " << msg;

            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }

            finishFeedSyncFailed(modelId);
    });
}

void Skywalker::finishFeedSync(int modelId, int index)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
        return;

    const int offsetY = mUserSettings.getFeedSyncOffsetY(mUserDid, model->getFeedUri());
    emit feedSyncOk(modelId, index, offsetY);
}

void Skywalker::finishFeedSyncFailed(int modelId)
{
    emit feedSyncFailed(modelId);
}

void Skywalker::getTimeline(int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get timeline:" << limit << "maxPages:" << maxPages << "minEntries:" << minEntries << "cursor:" << cursor;

    if (!mBsky)
    {
        qWarning() << "No client!!";
        return;
    }

    if (isGetTimelineInProgress())
    {
        qDebug() << "Get timeline still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    setGetTimelineInProgress(true);
    mBsky->getTimeline(limit, StringUtils::makeOptionalString(cursor), {},
       [this, maxPages, minEntries, cursor](ATProto::AppBskyFeed::OutputFeed::SharedPtr feed){
            setGetTimelineInProgress(false);

            if (cursor.isEmpty())
                mTimelineModel.clear();

            mTimelineModel.addFeed(std::move(feed), [this, maxPages, minEntries](int addedPosts){
                const int postsToAdd = minEntries - addedPosts;

                if (postsToAdd > 0)
                    getTimelineNextPage(maxPages - 1, postsToAdd);
            });
       },
       [this](const QString& error, const QString& msg){
            qInfo() << "getTimeline FAILED:" << error << " - " << msg;
            setGetTimelineInProgress(false);
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        }
    );
}

void Skywalker::getTimelinePrepend(int autoGapFill, int pageSize, const updateTimelineCb& cb)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get timeline prepend, autoGapFill:" << autoGapFill << "pageSize:" << pageSize;

    if (isGetTimelineInProgress())
    {
        qDebug() << "Get timeline still in progress";
        return;
    }

    if (mTimelineModel.rowCount() >= PostFeedModel::MAX_TIMELINE_SIZE)
    {
        qDebug() << "Timeline is full:" << mTimelineModel.rowCount();
        return;
    }

    setGetTimelineInProgress(true);
    setAutoUpdateTimelineInProgress(true);

    mBsky->getTimeline(pageSize, {}, {},
        [this, autoGapFill, cb](auto feed){
            setGetTimelineInProgress(false);
            setAutoUpdateTimelineInProgress(false);

            mTimelineModel.prependFeed(std::move(feed), [this, autoGapFill, cb](int, int gapId){
                qDebug() << "Feed prepended, gapId:" << gapId;

                if (gapId > 0)
                {
                    if (autoGapFill > 0)
                    {
                        getTimelineForGap(gapId, autoGapFill - 1, false, cb);
                        return;
                    }
                    else
                    {
                        qDebug() << "Gap created, no auto gap fill";
                    }
                }

                if (cb)
                {
                    qDebug() << "Callback";
                    cb(false);
                }
                else
                {
                    qDebug() << "No callback";
                }
            });
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "getTimelinePrepend FAILED:" << error << " - " << msg;
            setGetTimelineInProgress(false);
            setAutoUpdateTimelineInProgress(false);
            // No need to bother the user with an error message.
            // We will retry on next update/refresh attempt.
        }
        );
}

void Skywalker::getTimelineForGap(int gapId, int autoGapFill, bool userInitiated, const updateTimelineCb& cb)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get timeline for gap:" << gapId << "autoGapFill" << autoGapFill;

    if (isGetTimelineInProgress())
    {
        qDebug() << "Get timeline still in progress";
        return;
    }

    const Post* post = mTimelineModel.getGapPlaceHolder(gapId);
    if (!post || !post->isGap())
    {
        qWarning() << "NO GAP:" << gapId;
        return;
    }

    std::optional<QString> cur = post->getGapCursor();
    if (!cur || cur->isEmpty())
    {
        qWarning() << "NO CURSOR FOR GAP:" << gapId;
        return;
    }

    qDebug() << "Set gap cursor:" << *cur;

    setGetTimelineInProgress(true);
    setAutoUpdateTimelineInProgress(!userInitiated);

    mBsky->getTimeline(TIMELINE_GAP_FILL_SIZE, cur, {},
        [this, gapId, autoGapFill, userInitiated, cb](auto feed){
            mTimelineModel.clearLastInsertedRowIndex();
            setGetTimelineInProgress(false);
            setAutoUpdateTimelineInProgress(false);

            mTimelineModel.gapFillFeed(std::move(feed), gapId, [this, autoGapFill, userInitiated, cb](int, int newGapId){
                if (userInitiated)
                {
                    const int gapEndIndex = mTimelineModel.getLastInsertedRowIndex();

                    if (gapEndIndex >= 0)
                        emit gapFilled(gapEndIndex);
                }

                if (newGapId > 0)
                {
                    if (autoGapFill > 0)
                    {
                        getTimelineForGap(newGapId, autoGapFill - 1, userInitiated, cb);
                        return;
                    }
                    else
                    {
                        qDebug() << "Gap created, no auto gap fill";
                    }
                }

                if (cb)
                    cb(true);
            });
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "getTimelineForGap FAILED:" << error << " - " << msg;
            setGetTimelineInProgress(false);
            setAutoUpdateTimelineInProgress(false);
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        }
        );
}

void Skywalker::getTimelineNextPage(int maxPages, int minEntries)
{
    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const QString& cursor = mTimelineModel.getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    if (mTimelineModel.rowCount() >= PostFeedModel::MAX_TIMELINE_SIZE)
    {
        qInfo() << "Time line size:" << mTimelineModel.rowCount() << "remove head posts:" << TIMELINE_ADD_PAGE_SIZE;
        mTimelineModel.removeHeadPosts(TIMELINE_ADD_PAGE_SIZE);
    }

    getTimeline(TIMELINE_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

void Skywalker::getFeed(int modelId, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get feed model:" << modelId << "cursor:" << cursor;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const QString& feedUri = model->getGeneratorView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);

    mBsky->getFeed(feedUri, limit, StringUtils::makeOptionalString(cursor), langs,
        [this, modelId, maxPages, minEntries, cursor](ATProto::AppBskyFeed::OutputFeed::SharedPtr feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            model->addFeed(std::move(feed), [this, modelId, maxPages, minEntries](int addedPosts){
                const int postsToAdd = minEntries - addedPosts;

                if (postsToAdd > 0)
                    getFeedNextPage(modelId, maxPages - 1, postsToAdd);
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qInfo() << "getFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getFeedNextPage(int modelId, int maxPages, int minEntries)
{
    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const QString& cursor = model->getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getFeed(modelId, FEED_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

void Skywalker::getFeedPrepend(int modelId, int autoGapFill, int limit)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get feed prepend model:" << modelId << "autoGapFill:" << autoGapFill << "limit:" << limit;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }


    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& feedUri = model->getGeneratorView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);
    model->setAutoUpdateInProgress(true);

    mBsky->getFeed(feedUri, limit, {}, langs,
        [this, modelId, autoGapFill](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            model->setAutoUpdateInProgress(false);

            model->prependFeed(std::move(feed), [this, modelId, autoGapFill](int, int gapId){
                auto* model = getPostFeedModel(modelId);

                if (!model)
                {
                    qWarning() << "Model does not exist:" << modelId;
                    return;
                }

                qDebug() << "Feed prepended:" << model->getFeedName() << "gapId:" << gapId;

                if (gapId > 0)
                {
                    if (autoGapFill > 0)
                        getFeedForGap(modelId, gapId, autoGapFill - 1, false);
                    else
                        qDebug() << "Gap created, no auto gap fill:" << model->getFeedName();
                }
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "getFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setAutoUpdateInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getFeedForGap(int modelId, int gapId, int autoGapFill, bool userInitiated)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get feed for gap model:" << modelId << "gapId:" << gapId << "autoGapFill:" << autoGapFill << "userInitiated:" << userInitiated;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }


    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const Post* post = model->getGapPlaceHolder(gapId);
    if (!post || !post->isGap())
    {
        qWarning() << "NO GAP:" << model->getFeedName() << "gapId:" << gapId;
        return;
    }

    std::optional<QString> cur = post->getGapCursor();
    if (!cur || cur->isEmpty())
    {
        qWarning() << "NO CURSOR FOR GAP:" << model->getFeedName() << "gapId:" << gapId;
        return;
    }

    qDebug() << "Set gap cursor:" << *cur;

    const QString& feedUri = model->getGeneratorView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);
    model->setAutoUpdateInProgress(!userInitiated);

    mBsky->getFeed(feedUri, FEED_GAP_FILL_SIZE, cur, langs,
        [this, modelId, gapId, autoGapFill, userInitiated](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            model->setAutoUpdateInProgress(false);
            model->clearLastInsertedRowIndex();

            model->gapFillFeed(std::move(feed), gapId, [this, modelId, gapId, autoGapFill, userInitiated](int, int newGapId){
                auto* model = getPostFeedModel(modelId);

                if (!model)
                {
                    qWarning() << "Model does not exist:" << modelId;
                    return;
                }

                if (userInitiated)
                {
                    const int gapEndIndex = model->getLastInsertedRowIndex();

                    if (gapEndIndex >= 0)
                        emit feedGapFilled(modelId, gapEndIndex);
                }

                if (newGapId > 0)
                {
                    if (autoGapFill > 0)
                        getFeedForGap(modelId, gapId, autoGapFill - 1, userInitiated);
                    else
                        qDebug() << "Gap created, no auto gap fill:" << model->getFeedName();
                }
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "getFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setAutoUpdateInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

bool Skywalker::updateFeed(int modelId, int autoGapFill, int limit)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return false;
    }

    if (!mUserSettings.mustSyncFeed(mUserDid, model->getFeedUri()))
    {
        qDebug() << "Sync not enabled:" << model->getFeedName();
        return false;
    }

    qDebug() << "Update feed:" << model->getFeedName() << "autoGapFill:" << autoGapFill << "limit:" << limit;
    getFeedPrepend(modelId, autoGapFill, limit);
    model->updatePostIndexedSecondsAgo();
    return true;
}

void Skywalker::getListFeed(int modelId, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get list feed model:" << modelId << "cursor:" << cursor;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }


    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const QString& listUri = model->getListView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);

    mBsky->getListFeed(listUri, limit, StringUtils::makeOptionalString(cursor), {}, langs,
        [this, modelId, maxPages, minEntries, cursor](ATProto::AppBskyFeed::OutputFeed::SharedPtr feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            model->addFeed(std::move(feed), [this, modelId, maxPages, minEntries](int addedPosts){
                const int postsToAdd = minEntries - addedPosts;

                if (postsToAdd > 0)
                    getListFeedNextPage(modelId, maxPages - 1, postsToAdd);
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getListFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getListFeedNextPage(int modelId, int maxPages, int minEntries)
{
    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const QString& cursor = model->getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getListFeed(modelId, FEED_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

void Skywalker::getListFeedPrepend(int modelId, int autoGapFill, int limit)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get list feed prepend model:" << modelId << "autoGapFill:" << autoGapFill << "limit:" << limit;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }


    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& feedUri = model->getListView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);
    model->setAutoUpdateInProgress(true);

    mBsky->getListFeed(feedUri, limit, {}, {}, langs,
        [this, modelId, autoGapFill](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            model->setAutoUpdateInProgress(false);

            model->prependFeed(std::move(feed), [this, modelId, autoGapFill](int, int gapId){
                auto* model = getPostFeedModel(modelId);

                if (!model)
                {
                    qWarning() << "Model does not exist:" << modelId;
                    return;
                }

                qDebug() << "Feed prepended:" << model->getFeedName() << "gapId:" << gapId;

                if (gapId > 0)
                {
                    if (autoGapFill > 0)
                        getListFeedForGap(modelId, gapId, autoGapFill - 1, false);
                    else
                        qDebug() << "Gap created, no auto gap fill:" << model->getFeedName();
                }
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "getFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setAutoUpdateInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getListFeedForGap(int modelId, int gapId, int autoGapFill, bool userInitiated)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get list feed for gap model:" << modelId << "gapId:" << gapId << "autoGapFill:" << autoGapFill << "userInitiated:" << userInitiated;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }


    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const Post* post = model->getGapPlaceHolder(gapId);
    if (!post || !post->isGap())
    {
        qWarning() << "NO GAP:" << model->getFeedName() << "gapId:" << gapId;
        return;
    }

    std::optional<QString> cur = post->getGapCursor();
    if (!cur || cur->isEmpty())
    {
        qWarning() << "NO CURSOR FOR GAP:" << model->getFeedName() << "gapId:" << gapId;
        return;
    }

    qDebug() << "Set gap cursor:" << *cur;

    const QString& feedUri = model->getListView().getUri();
    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);
    model->setGetFeedInProgress(true);
    model->setAutoUpdateInProgress(!userInitiated);

    mBsky->getListFeed(feedUri, FEED_GAP_FILL_SIZE, cur, {}, langs,
        [this, modelId, gapId, autoGapFill, userInitiated](auto feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            model->setAutoUpdateInProgress(false);
            model->clearLastInsertedRowIndex();

            model->gapFillFeed(std::move(feed), gapId, [this, modelId, gapId, autoGapFill, userInitiated](int, int newGapId){
                auto* model = getPostFeedModel(modelId);

                if (!model)
                {
                    qWarning() << "Model does not exist:" << modelId;
                    return;
                }

                if (userInitiated)
                {
                    const int gapEndIndex = model->getLastInsertedRowIndex();

                    if (gapEndIndex >= 0)
                        emit feedGapFilled(modelId, gapEndIndex);
                }

                if (newGapId > 0)
                {
                    if (autoGapFill > 0)
                        getListFeedForGap(modelId, gapId, autoGapFill - 1, userInitiated);
                    else
                        qDebug() << "Gap created, no auto gap fill:" << model->getFeedName();
                }
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qWarning() << "getFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setAutoUpdateInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

bool Skywalker::updateListFeed(int modelId, int autoGapFill, int limit)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return false;
    }

    if (!mUserSettings.mustSyncFeed(mUserDid, model->getFeedUri()))
    {
        qDebug() << "Sync not enabled:" << model->getFeedName();
        return false;
    }

    qDebug() << "Update feed:" << model->getFeedName() << "autoGapFill:" << autoGapFill << "limit:" << limit;
    getListFeedPrepend(modelId, autoGapFill, limit);
    model->updatePostIndexedSecondsAgo();
    return true;
}

void Skywalker::getPostVersionsFeed(int modelId)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get post versions model:" << modelId;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& postUri = model->getPostUri();
    model->setGetFeedInProgress(true);

    mBsky->getPostVersions(postUri,
        [this, modelId](ATProto::AppBskyFeed::GetPostVersionsOutput::SharedPtr output){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);
            model->setPostViewList(std::move(output->mVersions));
            PostEditHistory editHistory{*model};
            editHistory.markEditedElements();
        },
        [this, modelId](const QString& error, const QString& msg){
            // TODO: refactor duplicate code
            qDebug() << "getPostVersionsFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getQuotesFeed(int modelId, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get quotes feed model:" << modelId << "cursor:" << cursor;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const QString& quoteUri = model->getPostUri();
    model->setGetFeedInProgress(true);

    mBsky->getQuotes(quoteUri, {}, limit, StringUtils::makeOptionalString(cursor), model->getSortOrder(),
        [this, modelId, maxPages, minEntries, cursor](ATProto::AppBskyFeed::GetQuotesOutput::SharedPtr feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            model->addFeed(std::move(feed), [this, modelId, maxPages, minEntries](int addedPosts){
                const int postsToAdd = minEntries - addedPosts;

                if (postsToAdd > 0)
                    getFeedNextPage(modelId, maxPages - 1, postsToAdd);
            });
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getQuotesFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getQuotesFeedNextPage(int modelId, int maxPages, int minEntries)
{
    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const QString& cursor = model->getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getQuotesFeed(modelId, FEED_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

void Skywalker::getQuoteChain(int modelId)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get quote chain model:" << modelId;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& quoteUri = model->getPostUri();
    model->setGetFeedInProgress(true);
    model->clear();

    getQuoteChain(modelId, quoteUri, {});
}

void Skywalker::getQuoteChainNextPage(int modelId)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get quote chain next page model:" << modelId;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const QString& cursor = model->getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    // The next URI of the next quoted post is set as cursor
    qDebug() << "Cursor:" << cursor;
    model->setGetFeedInProgress(true);
    getQuoteChain(modelId, cursor, {});
}

void Skywalker::getQuoteChain(int modelId, const QString& nextPostUri, std::deque<Post> quoteChain)
{
    qDebug() << "Get quote chain model:" << modelId << "next:" << nextPostUri << "chain size:" << quoteChain.size();

    // The URI will be empty in case of a deleted or blocked post
    if (nextPostUri.isEmpty() || quoteChain.size() >= QUOTE_CHAIN_PAGE_SIZE)
    {
        setQuoteChainInModel(modelId, std::move(quoteChain));
        return;
    }

    mBsky->getPosts({ nextPostUri },
        [this, modelId, quoteChain](auto output){
            if (output->mPosts.empty())
            {
                qWarning() << "Failed to get posts";

                auto* model = getPostFeedModel(modelId);

                if (model)
                {
                    setQuoteChainInModel(modelId, std::move(quoteChain));
                    model->setFeedError(tr("Failed to get posts"));
                }

                return;
            }

            const Post post(output->mPosts.front());
            auto chain = std::move(quoteChain);
            chain.push_back(post);

            const auto record = post.getRecordViewFromRecordOrRecordWithMedia();
            QString uri = record ? record->getUri() : "";
            getQuoteChain(modelId, uri, std::move(chain));
        },
        [this, modelId, quoteChain](const QString& error, const QString& msg){
            qDebug() << "getPosts FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                setQuoteChainInModel(modelId, std::move(quoteChain));
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::setQuoteChainInModel(int modelId, std::deque<Post> quoteChain)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    model->setGetFeedInProgress(false);
    model->addQuoteChain(std::move(quoteChain));
}

void Skywalker::getAlsoLikedFeed(int modelId, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get also-ilked feed model:" << modelId << "cursor:" << cursor;

    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const QString& postUri = model->getPostUri();
    model->setGetFeedInProgress(true);

    getForYou()->alsoLiked(postUri, StringUtils::makeOptionalString(cursor),
        [this, modelId, cursor](ATProto::AppBskyFeed::OutputFeed::SharedPtr feed){
            auto* model = getPostFeedModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->setFeed(std::move(feed));
            else
                model->addFeed(std::move(feed));
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getQuotesFeed FAILED:" << error << " - " << msg;
            auto* model = getPostFeedModel(modelId);

            if (model)
            {
                model->setGetFeedInProgress(false);
                model->setFeedError(msg);
            }
            else
            {
                qWarning() << "Model does not exist:" << modelId;
            }
        });
}

void Skywalker::getAlsoLikedFeedNextPage(int modelId)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const QString& cursor = model->getLastCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getAlsoLikedFeed(modelId, cursor);
}

void Skywalker::setAutoUpdateTimelineInProgress(bool inProgress)
{
    mAutoUpdateTimelineInProgress = inProgress;
    emit autoUpdateTimeLineInProgressChanged();
}

void Skywalker::setGetTimelineInProgress(bool inProgress)
{
    mTimelineModel.setGetFeedInProgress(inProgress);
    emit getTimeLineInProgressChanged();
}

bool Skywalker::isGetTimelineInProgress() const
{
    return mTimelineModel.isGetFeedInProgress();
}

void Skywalker::setGetPostThreadInProgress(bool inProgress)
{
    mGetPostThreadInProgress = inProgress;
    emit getPostThreadInProgressChanged();
}

void Skywalker::incGetDetailedProfileInProgress()
{
    ++mGetDetailedProfileInProgress;
    emit getDetailedProfileInProgressChanged();
}

void Skywalker::decGetDetailedProfileInProgress()
{
    --mGetDetailedProfileInProgress;
    emit getDetailedProfileInProgressChanged();
}

void Skywalker::setUnreadNotificationCount(int unread)
{
    if (unread != mUnreadNotificationCount)
    {
        mUnreadNotificationCount = unread;
        qDebug() << "Unread:" << mUnreadNotificationCount;
        emit unreadNotificationCountChanged();
    }
}

// NOTE: indices can be -1 if the UI cannot determine the index
void Skywalker::timelineMovementEnded(int firstVisibleIndex, int lastVisibleIndex, int lastVisibleOffsetY)
{
    Q_UNUSED(firstVisibleIndex)

    if (mSignOutInProgress)
        return;

    if (firstVisibleIndex < 0 || lastVisibleIndex < 0)
        return;

    saveSyncTimestamp(lastVisibleIndex, lastVisibleOffsetY);

    const int maxTailSize = mTimelineModel.hasFilters() ? PostFeedModel::MAX_TIMELINE_SIZE * 0.6 : TIMELINE_DELETE_SIZE * 2;
    const int remainsSize = mTimelineModel.isReverseFeed() ? firstVisibleIndex : mTimelineModel.rowCount() - lastVisibleIndex;

    if (remainsSize > maxTailSize)
        mTimelineModel.removeTailPosts(remainsSize - (maxTailSize - TIMELINE_DELETE_SIZE));

    if (remainsSize < TIMELINE_NEXT_PAGE_THRESHOLD && !isGetTimelineInProgress())
        getTimelineNextPage();
}

void Skywalker::feedMovementEnded(int modelId, QEnums::ContentMode contentMode, int lastVisibleIndex, int lastVisibleOffsetY)
{
    auto* model = getPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "No model:" << modelId;
        return;
    }

    if (model->getFeedType() != QEnums::FEED_LIST && model->getFeedType() != QEnums::FEED_GENERATOR)
        return;

    if (mUserSettings.mustSyncFeed(mUserDid, model->getFeedUri()))
    {
        const QString feedUri = model->getFeedUri();
        AbstractPostFeedModel& viewModel = model->getViewModel(contentMode);
        saveFeedSyncTimestamp(viewModel, feedUri, lastVisibleIndex, lastVisibleOffsetY);
    }
}

void Skywalker::searchFeedMovementEnded(int modelId, const QString& searchKey, QEnums::ContentMode contentMode, int lastVisibleIndex, int lastVisibleOffsetY)
{
    auto* model = getSearchPostFeedModel(modelId);

    if (!model)
    {
        qWarning() << "No model:" << modelId;
        return;
    }

    if (mUserSettings.mustSyncSearchFeed(mUserDid, searchKey))
    {
        AbstractPostFeedModel& viewModel = model->getViewModel(contentMode);
        saveSearchFeedSyncTimestamp(viewModel, searchKey, lastVisibleIndex, lastVisibleOffsetY);
    }
}

void Skywalker::getPostThread(const QString& uri, QEnums::PostThreadType postThreadType)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get post thread:" << uri << "type:" << (int)postThreadType;

    if (mGetPostThreadInProgress)
    {
        qDebug() << "Get post thread still in progress";
        return;
    }

    std::optional<int> parentHeight;

    if (postThreadType == QEnums::POST_THREAD_ENTRY_AUTHOR_POSTS)
        parentHeight = 0;

    setGetPostThreadInProgress(true);
    mBsky->getPostThread(uri, {}, parentHeight,
        [this, uri, postThreadType](auto thread){
            setGetPostThreadInProgress(false);

            auto model = std::make_unique<PostThreadModel>(uri, postThreadType,
                mUserSettings.getReplyOrder(mUserDid),
                mUserSettings.getReplyOrderThreadFirst(mUserDid),
                mUserDid, mContentFilter,
                mMutedWords, *mFocusHashtags, mSeenHashtags,
                &mUserSettings, this);

            auto* m = model.get();
            const int id = addModelToStore<PostThreadModel>(std::move(model), mPostThreadModels);

            m->setPostThread(thread, [this, id, postThreadType](int postEntryIndex){
                if (postEntryIndex < 0)
                {
                    qDebug() << "No thread posts";
                    mPostThreadModels.remove(id);
                    emit statusMessage(mUserDid, "Could not open post", QEnums::STATUS_LEVEL_ERROR);
                    return;
                }

                const auto& model = *mPostThreadModels.get(id);
                const QString uri = model->getPostToAttachMore();

                if (!uri.isEmpty())
                {
                    addPostThread(uri, id);
                }
                else
                {
                    qDebug() << "No more posts to add";

                    if (postThreadType == QEnums::POST_THREAD_UNROLLED)
                    {
                        auto* m = getPostThreadModel(id);
                        Q_ASSERT(m);

                        if (m)
                            m->unrollThread();
                        else
                            qWarning() << "Model does not exist:" << id;
                    }
                }

                emit postThreadOk(mUserDid, id, postEntryIndex);
            });
        },
        [this](const QString& error, const QString& msg){
            setGetPostThreadInProgress(false);
            qDebug() << "getPostThread FAILED:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::addPostThread(const QString& uri, int modelId, int maxPages)
{
    Q_ASSERT(modelId >= 0);
    qDebug() << "Add post thread:" << uri << "model:" << modelId << "maxPages:" << maxPages;

    auto model = getPostThreadModel(modelId);

    if (!model)
    {
        qWarning() << "No model:" << modelId;
        return;
    }

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";

        if (model->isUnrollThread())
            model->unrollThread();

        return;
    }

    if (mGetPostThreadInProgress)
    {
        qDebug() << "Get post thread still in progress";
        return;
    }

    setGetPostThreadInProgress(true);
    mBsky->getPostThread(uri, {}, 0,
        [this, modelId, maxPages](auto thread){
            setGetPostThreadInProgress(false);
            auto model = getPostThreadModel(modelId);

            if (!model)
            {
                qWarning() << "Model does not exist:" << modelId;
                return;
            }

            model->addMorePosts(thread, [this, modelId, maxPages](bool added){
                auto model = getPostThreadModel(modelId);

                if (!model)
                {
                    qWarning() << "Model does not exist:" << modelId;
                    return;
                }

                if (added)
                {
                    const QString leafUri = model->getPostToAttachMore();

                    if (!leafUri.isEmpty())
                    {
                        addPostThread(leafUri, modelId, maxPages - 1);
                        return;
                    }
                }

                qDebug() << "No more posts to add";

                if (model->isUnrollThread())
                    model->unrollThread();
            });
        },
        [this](const QString& error, const QString& msg){
            setGetPostThreadInProgress(false);
            qDebug() << "addPostThread FAILED:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::addOlderPostThread(int modelId)
{
    Q_ASSERT(modelId >= 0);
    qDebug() << "Add older post thread, model:" << modelId;

    if (mGetPostThreadInProgress)
    {
        qDebug() << "Get post thread still in progress";
        return;
    }

    auto model = getPostThreadModel(modelId);

    if (!model)
    {
        qWarning() << "Model does not exist";
        return;
    }

    const QString rootUri = model->getRootUri();

    if (rootUri.isEmpty())
    {
        qWarning() << "Post thread is empty";
        return;
    }

    setGetPostThreadInProgress(true);
    mBsky->getPostThread(rootUri, 0, {},
        [this, modelId](auto thread){
            setGetPostThreadInProgress(false);
            auto model = getPostThreadModel(modelId);

            if (model)
                model->addOlderPosts(thread);
            else
                qWarning() << "Model does not exist:" << modelId;
        },
        [this](const QString& error, const QString& msg){
            setGetPostThreadInProgress(false);
            qDebug() << "addOlderPostThread FAILED:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

int Skywalker::createPostThreadModel(const QString& uri, QEnums::PostThreadType type)
{
    qDebug() << "Create post thread model:" << uri << "type:" << (int)type;
    auto model = std::make_unique<PostThreadModel>(
        uri, type, mUserSettings.getReplyOrder(mUserDid),
        mUserSettings.getReplyOrderThreadFirst(mUserDid),
        mUserDid, mContentFilter,
        mMutedWords, *mFocusHashtags, mSeenHashtags,
        &mUserSettings, this);
    const int id = addModelToStore<PostThreadModel>(std::move(model), mPostThreadModels);
    return id;
}

PostThreadModel* Skywalker::getPostThreadModel(int id) const
{
    qDebug() << "Get post thread model:" << id;
    auto* model = mPostThreadModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removePostThreadModel(int id)
{
    qDebug() << "Remove model:" << id;
    mPostThreadModels.remove(id);
}

void Skywalker::updatePostIndexedSecondsAgo()
{
    makeLocalModelChange([](LocalPostModelChanges* model){ model->updatePostIndexedSecondsAgo(); });
}

void Skywalker::refreshAllModels()
{
    mTimelineModel.refreshAllData();
    mNotificationListModel.refreshAllData();
    mMentionListModel.refreshAllData();

    for (auto& [_, model] : mPostThreadModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mAuthorFeedModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mSearchPostFeedModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mPostFeedModels.items())
        model->refreshAllData();

    if (mBookmarksModel)
        mBookmarksModel->refreshAllData();

    for (auto& [_, model] : mFeedListModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mListListModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mAuthorListModels.items())
        model->refreshAllData();

    for (auto& [_, model] : mNotificationListModels.items())
        model->refreshAllData();
}

void Skywalker::makeLocalModelChange(const std::function<void(LocalProfileChanges*)>& update)
{
    // Apply change to all active models. When a model gets refreshed (after clear)
    // or deleted, then the local changes will disapper.

    update(&mTimelineModel);
    mTimelineModel.makeLocalFilteredModelChange(update);
    update(&mNotificationListModel);
    update(&mMentionListModel);

    for (auto& [_, model] : mPostThreadModels.items())
        update(model.get());

    for (auto& [_, model] : mAuthorFeedModels.items())
        update(model.get());

    for (auto& [_, model] : mSearchPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    for (auto& [_, model] : mPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    if (mBookmarksModel)
        update(mBookmarksModel.get());

    for (auto& [_, model] : mFeedListModels.items())
        update(model.get());

    for (auto& [_, model] : mListListModels.items())
        update(model.get());

    for (auto& [_, model] : mNotificationListModels.items())
        update(model.get());
}

void Skywalker::makeLocalModelChange(const std::function<void(LocalPostModelChanges*)>& update)
{
    // Apply change to all active models. When a model gets refreshed (after clear)
    // or deleted, then the local changes will disapper.

    update(&mTimelineModel);
    mTimelineModel.makeLocalFilteredModelChange(update);
    update(&mNotificationListModel);
    update(&mMentionListModel);

    for (auto& [_, model] : mPostThreadModels.items())
        update(model.get());

    for (auto& [_, model] : mAuthorFeedModels.items())
        update(model.get());

    for (auto& [_, model] : mSearchPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    for (auto& [_, model] : mPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    if (mBookmarksModel)
        update(mBookmarksModel.get());

    for (auto& [_, model] : mNotificationListModels.items())
        update(model.get());
}

void Skywalker::makeLocalModelChange(const std::function<void(LocalAuthorModelChanges*)>& update)
{
    for (auto& [_, model] : mAuthorListModels.items())
        update(model.get());

    if (mChat)
        mChat->makeLocalModelChange(update);


    // Post feed models
    update(&mTimelineModel);
    mTimelineModel.makeLocalFilteredModelChange(update);
    update(&mNotificationListModel);
    update(&mMentionListModel);

    for (auto& [_, model] : mPostThreadModels.items())
        update(model.get());

    for (auto& [_, model] : mAuthorFeedModels.items())
        update(model.get());

    for (auto& [_, model] : mSearchPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    for (auto& [_, model] : mPostFeedModels.items())
    {
        update(model.get());
        model->makeLocalFilteredModelChange(update);
    }

    if (mBookmarksModel)
        update(mBookmarksModel.get());

    for (auto& [_, model] : mNotificationListModels.items())
        update(model.get());
}

void Skywalker::makeLocalModelChange(const std::function<void(LocalFeedModelChanges*)>& update)
{
    for (auto& [_, model] : mFeedListModels.items())
        update(model.get());
}

void Skywalker::makeLocalModelChange(const std::function<void(LocalListModelChanges*)>& update)
{
    for (auto& [_, model] : mListListModels.items())
        update(model.get());

    for (auto& [_, model] : mStarterPackListModels.items())
        update(model.get());
}

void Skywalker::addFeedInteraction(const QString& feedDid, ATProto::AppBskyFeed::Interaction::EventType event,
                        const QString& postUri, const QString& feedContext)
{
    if (feedDid.isEmpty())
        return;

    for (auto& [_, model] : mPostFeedModels.items())
    {
        // In the rare case we have multiple models for a feed, the interaction
        // only needs to be sent once.
        if (model->addFeedInteraction(feedDid, event, postUri, feedContext))
            break;
    }
}

void Skywalker::removeFeedInteraction(const QString& feedDid, ATProto::AppBskyFeed::Interaction::EventType event,
                           const QString& postUri)
{
    if (feedDid.isEmpty())
        return;

    // If there are multiple models for a a feed, make sure that the interaction
    // is removed from all models.
    for (auto& [_, model] : mPostFeedModels.items())
        model->removeFeedInteraction(feedDid, event, postUri);
}

void Skywalker::getNotifications(int limit, bool updateSeen, bool mentionsOnly, bool emitLoadedSignal, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get notifications:" << cursor << "mentionsOnly:" << mentionsOnly << "limit:" << limit;
    auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Get notifications still in progress";
        return;
    }

    model.setGetFeedInProgress(true);

    const auto reasons = mentionsOnly ?
        std::vector<ATProto::AppBskyNotification::NotificationReason>{
            ATProto::AppBskyNotification::NotificationReason::MENTION,
            ATProto::AppBskyNotification::NotificationReason::REPLY,
            ATProto::AppBskyNotification::NotificationReason::QUOTE } :
        std::vector<ATProto::AppBskyNotification::NotificationReason>{};

    mBsky->listNotifications(limit, StringUtils::makeOptionalString(cursor), {}, reasons,
        [this, mentionsOnly, emitLoadedSignal, cursor](auto ouput){
            const bool clearFirst = cursor.isEmpty();
            auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;

            model.addNotifications(std::move(ouput), mBsky, clearFirst,
                [this, mentionsOnly, emitLoadedSignal]{
                    auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;
                    model.setGetFeedInProgress(false);

                    if (emitLoadedSignal)
                    {
                        const int oldestUnreadIndex = model.getIndexOldestUnread();
                        emit unreadNotificationsLoaded(mentionsOnly, oldestUnreadIndex);
                    }
                });
        },
        [this, mentionsOnly](const QString& error, const QString& msg){
            qDebug() << "getNotifications FAILED:" << error << " - " << msg;
            auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;
            model.setGetFeedInProgress(false);
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        },
        updateSeen);

    if (updateSeen)
    {
        auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;
        model.setNotificationsSeen(true);
        mSessionManager.setUnreadExtraCount(mUserDid, 0);
        mSessionManager.setUnreadNotificationCount(mUserDid, 0);
    }
}

void Skywalker::getNotificationsNextPage(bool mentionsOnly)
{
    const auto& model = mentionsOnly ? mMentionListModel : mNotificationListModel;
    const QString& cursor = model.getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getNotifications(NOTIFICATIONS_ADD_PAGE_SIZE, false, mentionsOnly, false, cursor);
}

void Skywalker::getDetailedProfile(const QString& author, const QString& labelPrefsListUri)
{
    Q_ASSERT(mBsky);

    if (!mBsky)
    {
        qWarning() << "No bsky client";
        return;
    }

    qDebug() << "Get detailed profile:" << author;
    incGetDetailedProfileInProgress();

    mBsky->getProfile(author,
        [this, labelPrefsListUri](auto profile){
            decGetDetailedProfileInProgress();
            const DetailedProfile detailedProfile(profile);
            AuthorCache::instance().put(detailedProfile);
            emit getDetailedProfileOK(mUserDid, detailedProfile, labelPrefsListUri);
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "getDetailedProfile failed:" << error << " - " << msg;
            decGetDetailedProfileInProgress();
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::updateUserProfile(const QString& displayName, const QString& description,
                                const QString& avatar, const QString& pronouns)
{
    mUserProfile.setDisplayName(displayName);
    mUserProfile.setPronouns(pronouns);
    mUserProfile.setDescription(description);
    mUserProfile.setAvatarUrl(avatar);
    AuthorCache::instance().setUser(mUserProfile);

    makeLocalModelChange(
        [this](LocalProfileChanges* model){ model->updateProfile(mUserProfile); });

    emit userChanged();
}

void Skywalker::updateUserStatus(const ActorStatusView& status)
{
    mUserProfile.setActorStatus(status);
    AuthorCache::instance().setUser(mUserProfile);

    makeLocalModelChange(
        [this](LocalProfileChanges* model){ model->updateProfile(mUserProfile); });

    emit userChanged();
}

void Skywalker::getFeedGenerator(const QString& feedUri, bool viewPosts)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get feed generator:" << feedUri;

    mBsky->getFeedGenerator(feedUri,
        [this, viewPosts](auto output){
            emit getFeedGeneratorOK(mUserDid, GeneratorView(output->mView), viewPosts);
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "getFeedGenerator failed:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getStarterPackView(const QString& starterPackUri)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get starter pack view:" << starterPackUri;

    mBsky->getStarterPack(starterPackUri,
        [this](auto output){
            emit getStarterPackViewOk(mUserDid, StarterPackView(output->mStarterPack));
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "getStarterPackView failed:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::clearAuthorFeed(int id)
{
    Q_ASSERT(mBsky);
    qDebug() << "Clear author feed model:" << id;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed still in progress";
        return;
    }

    (*model)->clear();
}

void Skywalker::getAuthorFeed(int id, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author feed model:" << id << "cursor:" << cursor << "max pages:"
             << maxPages << "min entries:" << minEntries;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed still in progress";
        return;
    }

    bool includePins = false;
    std::optional<QString> filter;

    switch ((*model)->getFilter())
    {
    case QEnums::AUTHOR_FEED_FILTER_NONE:
        includePins = true;
        break;
    case QEnums::AUTHOR_FEED_FILTER_REPLIES:
        break;
    case QEnums::AUTHOR_FEED_FILTER_POSTS:
        includePins = true;
        filter = ATProto::AppBskyFeed::AuthorFeedFilter::POSTS_NO_REPLIES;
        break;
    case QEnums::AUTHOR_FEED_FILTER_MEDIA:
        filter = ATProto::AppBskyFeed::AuthorFeedFilter::POSTS_WITH_MEDIA;
        break;
    case QEnums::AUTHOR_FEED_FILTER_VIDEO:
        filter = ATProto::AppBskyFeed::AuthorFeedFilter::POSTS_WITH_VIDEO;
        break;
    case QEnums::AUTHOR_FEED_FILTER_REPOSTS:
        getAuthorRepostFeed(id, limit, cursor);
        return;
    }

    const auto& author = (*model)->getAuthor();
    qDebug() << "Get author feed:" << author.getHandle();

    (*model)->setGetFeedInProgress(true);
    mBsky->getAuthorFeed(author.getDid(), limit, StringUtils::makeOptionalString(cursor), filter, includePins,
        [this, id, maxPages, minEntries, cursor](auto feed){
            const auto* model = mAuthorFeedModels.get(id);

            if (!model)
                return; // user has closed the view

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            (*model)->addFeed(std::move(feed), [this, id, minEntries, maxPages](int added){
                // When replies are filtered out, a page can easily become empty
                int entriesToAdd = minEntries - added;

                if (entriesToAdd > 0)
                    getAuthorFeedNextPage(id, maxPages - 1, entriesToAdd);
                else
                    emit getAuthorFeedOk(id);
            });
        },
        [this, id](const QString& error, const QString& msg){
            const auto* model = mAuthorFeedModels.get(id);

            if (model) {
                (*model)->setGetFeedInProgress(false);
                (*model)->setFeedError(msg);
            }

            qDebug() << "getAuthorFeed failed:" << error << " - " << msg;
            emit getAuthorFeedFailed(id, error, msg);
        });
}

void Skywalker::getAuthorFeedNextPage(int id, int maxPages, int minEntries)
{
    qDebug() << "Get author feed next page, model:" << id << "max pages:" << maxPages
             << "min entries:" << minEntries;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        // Protection against infinite loop.
        qWarning() << "Maximum pages reached!";
        return;
    }

    auto* authorFeedModel = (*model).get();
    const auto& cursor = authorFeedModel->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    getAuthorFeed(id, AUTHOR_FEED_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

void Skywalker::getAuthorLikes(int id, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author likes model:" << id << "cursor:" << cursor << "max pages:"
             << maxPages << "min entries:" << minEntries;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author likes still in progress";
        return;
    }

    const auto& author = (*model)->getAuthor();
    qDebug() << "Get author likes:" << author.getHandle();

    (*model)->setGetFeedInProgress(true);
    mBsky->getActorLikes(author.getDid(), limit, StringUtils::makeOptionalString(cursor),
        [this, id, maxPages, minEntries, cursor](auto feed){
            const auto* model = mAuthorFeedModels.get(id);

            if (!model)
                return; // user has closed the view

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            (*model)->addFeed(std::move(feed), [this, id, minEntries, maxPages](int added){
                // When replies are filtered out, a page can easily become empty
                int entriesToAdd = minEntries - added;

                if (entriesToAdd > 0)
                    getAuthorLikesNextPage(id, maxPages - 1, entriesToAdd);
            });
        },
        [this, id](const QString& error, const QString& msg){
            const auto* model = mAuthorFeedModels.get(id);

            if (model) {
                (*model)->setGetFeedInProgress(false);
                (*model)->setFeedError(msg);
            }

            qDebug() << "getAuthorLikes failed:" << error << " - " << msg;
            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getAuthorLikesNextPage(int id, int maxPages, int minEntries)
{
    qDebug() << "Get author likes next page, model:" << id << "max pages:" << maxPages
             << "min entries:" << minEntries;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author likes still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        // Protection against infinite loop.
        qWarning() << "Maximum pages reached!";
        return;
    }

    auto* authorFeedModel = (*model).get();
    const auto& cursor = authorFeedModel->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    getAuthorLikes(id, AUTHOR_LIKES_ADD_PAGE_SIZE, maxPages, minEntries, cursor);
}

int Skywalker::createNotificationListModel()
{
    auto model = std::make_unique<NotificationListModel>(mContentFilter, mMutedWords, &mFollowsActivityStore, mUserDid, this);
    const int id = addModelToStore<NotificationListModel>(std::move(model), mNotificationListModels);
    return id;
}

NotificationListModel* Skywalker::getNotificationListModel(int id) const
{
    qDebug() << "Get notification list model:" << id;
    auto* model = mNotificationListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeNotificationListModel(int id)
{
    qDebug() << "Remove model:" << id;
    mNotificationListModels.remove(id);
}

int Skywalker::createAuthorFeedModel(const DetailedProfile& author, QEnums::AuthorFeedFilter filter)
{
    auto model = std::make_unique<AuthorFeedModel>(
        author, mUserDid, mContentFilter, mMutedWords, *mFocusHashtags,
        mSeenHashtags, &mUserSettings, this);
    model->setFilter(filter);
    const int id = addModelToStore<AuthorFeedModel>(std::move(model), mAuthorFeedModels);
    return id;
}

const AuthorFeedModel* Skywalker::getAuthorFeedModel(int id) const
{
    qDebug() << "Get author feed model:" << id;
    auto* model = mAuthorFeedModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeAuthorFeedModel(int id)
{
    qDebug() << "Remove model:" << id;
    mAuthorFeedModels.remove(id);
}

int Skywalker::createSearchPostFeedModel(const QString& searchKey, const QString& feedName, bool ignoreReverseSetting)
{
    qDebug() << "Create search post feed model:" << searchKey << "name:" << feedName;
    auto model = std::make_unique<SearchPostFeedModel>(
        searchKey, feedName, mUserDid, mContentFilter, mMutedWords,
        *mFocusHashtags, mSeenHashtags, &mUserSettings, this);
    model->setContentFilterStatsEnabled(mUserSettings.getContentFilterStatsEnabled());

    if (!ignoreReverseSetting)
        model->setReverseFeed(mUserSettings.getSearchFeedReverse(mUserDid, searchKey));

    const int id = addModelToStore<SearchPostFeedModel>(std::move(model), mSearchPostFeedModels);
    return id;
}

SearchPostFeedModel* Skywalker::getSearchPostFeedModel(int id) const
{
    qDebug() << "Get search post feed model:" << id;
    auto* model = mSearchPostFeedModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeSearchPostFeedModel(int id)
{
    qDebug() << "Remove model:" << id;
    mSearchPostFeedModels.remove(id);
}

int Skywalker::createFeedListModel()
{
    qDebug() << "Create feed list model";
    auto model = std::make_unique<FeedListModel>(mFavoriteFeeds, this, mUserDid, this);
    const int id = mFeedListModels.put(std::move(model));
    return id;
}

void Skywalker::getAuthorFeedList(const QString& did, int id, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author feed list:" << id << "did:" << did << "cursor:" << cursor;

    const auto* model = mFeedListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed list still in progress";
        return;
    }

    (*model)->setGetFeedInProgress(true);
    mBsky->getActorFeeds(did, {}, StringUtils::makeOptionalString(cursor),
        [this, id, cursor](auto output){
            const auto* model = mFeedListModels.get(id);

            if (!model)
                return; // user has closed the view

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            (*model)->addFeeds(std::move(output->mFeeds), output->mCursor.value_or(""));
        },
        [this, id](const QString& error, const QString& msg){
            const auto* model = mFeedListModels.get(id);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                (*model)->setFeedError(msg);
            }

            qDebug() << "getAuthorLikes failed:" << error << " - " << msg;
        });
}

void Skywalker::getAuthorFeedListNextPage(const QString& did, int id)
{
    qDebug() << "Get author feed list next page:" << id << "did:" << did;

    const auto* model = mFeedListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed list still in progress";
        return;
    }

    const auto& cursor = (*model)->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    getAuthorFeedList(did, id, cursor);
}

FeedListModel* Skywalker::getFeedListModel(int id) const
{
    qDebug() << "Get feed list model:" << id;
    auto* model = mFeedListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeFeedListModel(int id)
{
    qDebug() << "Remove feed list model:" << id;
    mFeedListModels.remove(id);
}

void Skywalker::getStarterPackList(int id, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author starter pack list:" << id << "cursor:" << cursor;

    const auto* model = mStarterPackListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author starter pack list still in progress";
        return;
    }

    const auto type = (*model)->getType();
    const auto& atId = (*model)->getAtId();
    qDebug() << "Get starter pack list:" << atId << "type:" << int(type);

    switch (type)
    {
    case StarterPackListModel::Type::STARTER_PACK_TYPE_AUTHOR:
        if ((*model)->needsMembershipInfo())
            getStarterPackListWithMembershipAll((*model)->getMemberCheckDid(), limit, maxPages, minEntries, cursor, id);
        else
            getStarterPackListAll(atId, limit, maxPages, minEntries, cursor, id);

        break;
    case StarterPackListModel::Type::STARTER_PACK_TYPE_SEARCH:
        qWarning() << "Should not get here";
        break;
    case StarterPackListModel::Type::STARTER_PACK_TYPE_MEMBER_OF:
        getBacklinks()->getMemberOfStarterPackList(atId, maxPages, minEntries, cursor, id);
        break;
    }
}

void Skywalker::getStarterPackListAll(const QString& did, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    auto* model = mStarterPackListModels.get(modelId);
    Q_ASSERT(model);
    (*model)->setGetFeedInProgress(true);

    mBsky->getActorStarterPacks(did, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            const auto* model = mStarterPackListModels.get(modelId);

            if (!model)
                return; // user has closed the view

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            const int added = (*model)->addStarterPacks(std::move(output->mStarterPacks), output->mCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getStarterPackListNextPage(modelId, limit, maxPages - 1, toAdd);
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getActorStarterPacks failed:" << error << " - " << msg;

            const auto* model = mStarterPackListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getStarterPackListWithMembershipAll(const QString& did, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    qDebug() << "Get starter packs with membership:" << did;

    auto* model = mStarterPackListModels.get(modelId);
    Q_ASSERT(model);
    (*model)->setGetFeedInProgress(true);

    mBsky->getStarterpacksWithMembership(did, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            const auto* model = mStarterPackListModels.get(modelId);

            if (!model)
                return; // user has closed the view

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            const int added = (*model)->addStarterPacks(std::move(output->mStarterPacksWithMembership), output->mCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getStarterPackListNextPage(modelId, limit, maxPages - 1, toAdd);
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getActorStarterPacksWithMembership failed:" << error << " - " << msg;

            const auto* model = mStarterPackListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getStarterPackListNextPage(int id, int limit, int maxPages, int minEntries)
{
    qDebug() << "Get starter pack list next page:" << id;

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const auto* model = mStarterPackListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    const auto& cursor = (*model)->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    getStarterPackList(id, limit, maxPages, minEntries, cursor);
}

int Skywalker::createStarterPackListModel(StarterPackListModel::Type type, const QString& atId)
{
    qDebug() << "Create starter pack list model";
    auto model = std::make_unique<StarterPackListModel>(type, atId, mUserDid, this);
    const int id = mStarterPackListModels.put(std::move(model));
    return id;
}

StarterPackListModel* Skywalker::getStarterPackListModel(int id) const
{
    qDebug() << "Get starter pack model:" << id;
    auto* model = mStarterPackListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeStarterPackListModel(int id)
{
    qDebug() << "Remove starter pack model:" << id;
    mStarterPackListModels.remove(id);
}

int Skywalker::createOzoneReportListModel(const QString& filter)
{
    qDebug() << "Create ozone report list model";
    auto model = std::make_unique<OzoneReportListModel>(filter, mUserDid, this);
    const int id = mOzoneReportListModels.put(std::move(model));
    return id;
}

OzoneReportListModel* Skywalker::getOzoneReportListModel(int id)
{
    qDebug() << "Get ozone report list model:" << id;
    auto* model = mOzoneReportListModels.get(id);
    return model ? model->get() : nullptr;
}


void Skywalker::removeOzoneReportListModel(int id)
{
    qDebug() << "Remove ozone report list model:" << id;
    mOzoneReportListModels.remove(id);
}

int Skywalker::createOzoneSubjectListModel(const QString& filter)
{
    qDebug() << "Create ozone subject list model";
    auto model = std::make_unique<OzoneSubjectListModel>(filter, mUserDid, this);
    const int id = mOzoneSubjectListModels.put(std::move(model));
    return id;
}

OzoneSubjectListModel* Skywalker::getOzoneSubjectListModel(int id)
{
    qDebug() << "Get ozone subject list model:" << id;
    auto* model = mOzoneSubjectListModels.get(id);
    return model ? model->get() : nullptr;
}


void Skywalker::removeOzoneSubjectListModel(int id)
{
    qDebug() << "Remove ozone subject list model:" << id;
    mOzoneSubjectListModels.remove(id);
}

template<typename ModelType>
int Skywalker::addModelToStore(ModelType::Ptr model, ItemStore<typename ModelType::Ptr>& store)
{
    auto* modelPtr = model.get();
    const int id = store.put(std::move(model));
    modelPtr->setModelId(id);

    return id;
}

int Skywalker::createPostFeedModel(const GeneratorView& generatorView)
{
    const PostFeedModel::FeedVariant feedVariant{generatorView};
    auto model = std::make_unique<PostFeedModel>(generatorView.getDisplayName(), &feedVariant,
            mUserDid, ListStore::NULL_STORE, mContentFilter, mMutedWords,
            *mFocusHashtags, mSeenHashtags, mUserPreferences, mUserSettings, mFollowsActivityStore,
            mBsky, this);
    model->enableLanguageFilter(true);
    model->setContentFilterStatsEnabled(mUserSettings.getContentFilterStatsEnabled());
    model->setReverseFeed(mUserSettings.getFeedReverse(mUserDid, generatorView.getUri()));
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createPostFeedModel(const ListViewBasic& listView)
{
    const PostFeedModel::FeedVariant feedVariant{listView};
    auto model = std::make_unique<PostFeedModel>(listView.getName(), &feedVariant,
                                                 mUserDid, ListStore::NULL_STORE,
                                                 mContentFilter, mMutedWords, *mFocusHashtags,
                                                 mSeenHashtags, mUserPreferences, mUserSettings,
                                                 mFollowsActivityStore, mBsky, this);
    model->enableLanguageFilter(true);
    model->setContentFilterStatsEnabled(mUserSettings.getContentFilterStatsEnabled());
    model->setReverseFeed(mUserSettings.getFeedReverse(mUserDid, listView.getUri()));
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createPostVersionsFeedModel(const QString& postUri)
{
    const PostFeedModel::FeedVariant feedVariant{postUri};
    auto model = std::make_unique<PostVersionsFeedModel>(tr("Edit history"), &feedVariant,
                                                 mUserDid, ListStore::NULL_STORE,
                                                 mContentFilter, mMutedWords, *mFocusHashtags,
                                                 mSeenHashtags, mUserPreferences, mUserSettings,
                                                 mFollowsActivityStore, mBsky, this);
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createQuotePostFeedModel(const QString& quoteUri, const QString& sortOrder)
{
    const PostFeedModel::FeedVariant feedVariant{quoteUri};
    auto model = std::make_unique<PostFeedModel>(tr("Quote posts"), &feedVariant,
                                                 mUserDid, ListStore::NULL_STORE,
                                                 mContentFilter, mMutedWords, *mFocusHashtags,
                                                 mSeenHashtags, mUserPreferences, mUserSettings,
                                                 mFollowsActivityStore, mBsky, this);
    model->setSortOrder(sortOrder);
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createQuoteChainPostFeedModel(const QString& quoteUri)
{
    const PostFeedModel::FeedVariant feedVariant{quoteUri};
    auto model = std::make_unique<PostFeedModel>(tr("Quote chain"), &feedVariant,
                                                 mUserDid, ListStore::NULL_STORE,
                                                 mContentFilter, mMutedWords, *mFocusHashtags,
                                                 mSeenHashtags, mUserPreferences, mUserSettings,
                                                 mFollowsActivityStore, mBsky, this);
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createAlsoLikedPostFeedModel(const QString& postUri)
{
    const PostFeedModel::FeedVariant feedVariant{postUri};
    auto model = std::make_unique<PostFeedModel>(tr("Also liked"), &feedVariant,
                                                 mUserDid, ListStore::NULL_STORE,
                                                 mContentFilter, mMutedWords, *mFocusHashtags,
                                                 mSeenHashtags, mUserPreferences, mUserSettings,
                                                 mFollowsActivityStore, mBsky, this);
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

int Skywalker::createFilteredPostFeedModel(QEnums::HideReasonType hideReason, const QString& highlightColor)
{
    const PostFeedModel::FeedVariant feedVariant{hideReason};
    auto model = std::make_unique<FilteredContentPostFeedModel>(
        tr("Filtered posts"), &feedVariant,
        mUserDid, ListStore::NULL_STORE,
        mContentFilter, mMutedWords, *mFocusHashtags,
        mSeenHashtags, mUserPreferences, mUserSettings,
        mFollowsActivityStore, mBsky, this);
    model->setHighlightColor(highlightColor);
    const int id = addModelToStore<PostFeedModel>(std::move(model), mPostFeedModels);
    return id;
}

PostFeedModel* Skywalker::getPostFeedModel(int id) const
{
    qDebug() << "Get post feed model:" << id;
    auto* model = mPostFeedModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removePostFeedModel(int id)
{
    qDebug() << "Remove model:" << id;
    mPostFeedModels.remove(id);
}

void Skywalker::getAuthorRepostFeed(int id, int limit, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author repost feed model:" << id << "cursor:" << cursor;

    const auto* model = mAuthorFeedModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author feed still in progress";
        return;
    }

    const auto& author = (*model)->getAuthor();
    qDebug() << "Get author repost feed:" << author.getHandle();
    const auto profile = author.getProfileBasicView();

    if (!profile)
    {
        qWarning() << "Cannot get profile:" << author.getDid() << author.getHandle();
        return;
    }

    (*model)->setGetFeedInProgress(true);
    postMaster()->getReposts(profile, std::min(limit, ATProto::PostMaster::MAX_GET_REPOSTS), cursor,
        [this, id, cursor](auto feed){
            const auto* model = mAuthorFeedModels.get(id);

            if (!model)
                return;

            (*model)->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                (*model)->clear();

            (*model)->addFeed(std::move(feed), [this, id](int){
                emit getAuthorFeedOk(id);
            });
        },
        [this, id](const QString& error, const QString& msg){
            const auto* model = mAuthorFeedModels.get(id);

            if (model) {
                (*model)->setGetFeedInProgress(false);
                (*model)->setFeedError(msg);
            }

            qDebug() << "getAuthorRepostFeed failed:" << error << " - " << msg;
            emit getAuthorFeedFailed(id, error, msg);
        });
}

void Skywalker::getLabelersAuthorList(int modelId)
{
    const std::vector<QString> labelers = mContentFilter.getSubscribedLabelerDidsOrdered();

    if (labelers.empty())
    {
        qDebug() << "No labelers";
        return;
    }

    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getProfiles(labelers,
        [this, modelId](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                auto profileDetailedList = output->mProfiles;
                (*model)->setGetFeedInProgress(false);
                (*model)->clear();
                std::sort(profileDetailedList.begin(), profileDetailedList.end(),
                    [](const auto& lhs, const auto& rhs){
                        if (lhs->mDid == ContentFilter::BLUESKY_MODERATOR_DID && lhs->mDid != rhs->mDid)
                            return true;

                        if (rhs->mDid == ContentFilter::BLUESKY_MODERATOR_DID && rhs->mDid != lhs->mDid)
                            return false;

                        return SearchUtils::normalizedCompare(
                            lhs->mDisplayName.value_or(lhs->mHandle),
                            rhs->mDisplayName.value_or(rhs->mHandle)) < 0;
                    });
                (*model)->addAuthors(std::move(profileDetailedList), "");
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getLabelersAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getActiveFollowsAuthorList(int modelId, const QString& cursor)
{
    qDebug() << "Get active follows, moded id:" << modelId << "cursor:" << cursor;
    const auto* model = mAuthorListModels.get(modelId);

    if (!model)
    {
        qWarning() << "No active follows model:" << modelId;
        return;
    }

    QString nextCursor = cursor;
    const std::vector<QString> dids = (*model)->getActiveFollowsDids(nextCursor);
    qDebug() << "#did:" << dids.size() << "next cursor:" << nextCursor;

    if (dids.empty())
    {
        qDebug() << "No active follows, cursor:" << cursor;
        return;
    }

    (*model)->setGetFeedInProgress(true);
    mBsky->getProfiles(dids,
        [this, modelId, nextCursor](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                (*model)->addAuthors(std::move(output->mProfiles), nextCursor);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getActiveFollowsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getFollowsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getFollows(atId, limit, StringUtils::makeOptionalString(cursor), {},
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mFollows), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getFollowsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getFollowersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getFollowers(atId, limit, StringUtils::makeOptionalString(cursor), {},
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mFollowers), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getFollowersAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getKnownFollowersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getKnownFollowers(atId, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mFollowers), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getKnownFollowersAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getBlocksAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getBlocks(limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mBlocks), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getBlocksAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getMutesAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getMutes(limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mMutes), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getMutesAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getActivitySubscriptionsAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->listActivitySubscriptions(limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mSubscriptions), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getActivitySubscriptionsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getSuggestionsAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    const QStringList langs = mUserSettings.getContentLanguages(mUserDid);

    mBsky->getSuggestions(limit, StringUtils::makeOptionalString(cursor), langs,
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mActors), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getSuggestionsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getLikesAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getLikes(atId, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (!model)
                return;

            (*model)->setGetFeedInProgress(false);
            ATProto::AppBskyActor::ProfileView::List profileList;

            for (const auto& like : output->mLikes)
                profileList.push_back(std::move(like->mActor));

            const int added = (*model)->addAuthors(std::move(profileList), output->mCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getLikesAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getRepostsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getRepostedBy(atId, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mRepostedBy), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getRepostsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getVerificationsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    qDebug() << "Get verification authors list:" << atId << "limit:" << limit << "cursor:" << cursor << "modelId:" << modelId;
    limit = std::min(limit, ATProto::GraphMaster::MAX_GET_VERIFICATIONS);
    const auto* model = mAuthorListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    // NOTE: add verifications as invalid, so they do not show up as a valid verification
    // on a profile. When you ask all verifications from a trusted verifier, e.g. Bluesky, then
    // the verification from Bluesky will be twice in the the list; first as the official
    // verification, second as a result of this request.
    mGraphUtils.graphMaster()->getVerifications(atId, false, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);
                const int added = (*model)->addAuthors(std::move(output->mVerifiedUsers), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getVerificationsAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getListMembersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    const auto* model = mAuthorListModels.get(modelId);

    // HACK: for the muted reposts and trusted verifiers lists an empty URI is passed when it is not created yet.
    if (atId.isEmpty())
        return;

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getList(atId, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries](auto output){
            const auto* model = mAuthorListModels.get(modelId);

            if (!model)
                return;

            (*model)->setGetFeedInProgress(false);
            const int added = (*model)->addAuthors(std::move(output->mItems), output->mCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getAuthorListNextPage(modelId, limit, maxPages - 1, toAdd);
        },
        [this, atId, modelId](const QString& error, const QString& msg){
            qDebug() << "getListMembersAuthorList failed:" << error << " - " << msg;

            const auto* model = mAuthorListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getAuthorList(int id, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get author list model:" << id << "maxPages:" << maxPages << "minEntries:" << minEntries << "cursor:" << cursor;

    const auto* model = mAuthorListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author list still in progress";
        return;
    }

    const AuthorListModel::Type type = (*model)->getType();
    const auto& atId = (*model)->getAtId();
    qDebug() << "Get author list:" << atId << "type:" << int(type);

    if (cursor.isEmpty())
        (*model)->clear();

    switch (type)
    {
    case AuthorListModel::Type::AUTHOR_LIST_FOLLOWS:
        getFollowsAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_FOLLOWERS:
        getFollowersAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_KNOWN_FOLLOWERS:
        getKnownFollowersAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_BLOCKS:
        getBlocksAuthorList(limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_ACTIVITY_SUBSCRIPTIONS:
        getActivitySubscriptionsAuthorList(limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_MUTES:
        getMutesAuthorList(limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_LIKES:
        getLikesAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_REPOSTS:
        getRepostsAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_SEARCH_RESULTS:
        Q_ASSERT(false);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_LIST_MEMBERS:
    case AuthorListModel::Type::AUTHOR_LIST_TRUSTED_VERIFIERS:
        getListMembersAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_SUGGESTIONS:
        getSuggestionsAuthorList(limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_LABELERS:
        getLabelersAuthorList(id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_ACTIVE_FOLLOWS:
        getActiveFollowsAuthorList(id, cursor);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_VERIFICATIONS:
        getVerificationsAuthorList(atId, limit, maxPages, minEntries, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_BLOCKED_BY:
        getBacklinks()->getBlockedByAuthorList(atId, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_VERIFIED_BY:
        getBacklinks()->getVerifiedByAuthorList(atId, cursor, id);
        break;
    case AuthorListModel::Type::AUTHOR_LIST_RSVP_GOING:
        getAtmoRsvpUtils()->getRsvpAuthorList(atId, CommunityEnums::RSVP_STATUS_GOING, cursor, id);
        break;
    }
}

void Skywalker::getAuthorListNextPage(int id, int limit, int maxPages, int minEntries)
{
    qDebug() << "Get author list next page, model:" << id << "limit:" << limit << "maxPages:" << maxPages << "minEntries:" << minEntries;

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const auto* model = mAuthorListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get author list still in progress";
        return;
    }

    auto* authorListModel = (*model).get();
    const auto& cursor = authorListModel->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of list reached.";
        return;
    }

    getAuthorList(id, limit, maxPages, minEntries, cursor);
}

int Skywalker::createAuthorListModel(AuthorListModel::Type type, const QString& atId)
{
    auto model = std::make_unique<AuthorListModel>(type, atId, mTimelineHide,
                                                   mFollowsActivityStore, mContentFilter,
                                                   mUserDid, this);
    const int id = mAuthorListModels.put(std::move(model));
    return id;
}

AuthorListModel* Skywalker::getAuthorListModel(int id) const
{
    qDebug() << "Get author list model:" << id;
    auto* model = mAuthorListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeAuthorListModel(int id)
{
    qDebug() << "Remove model:" << id;
    mAuthorListModels.remove(id);
}

void Skywalker::getListList(int id, int limit, int maxPages, int minEntries, const QString& cursor)
{
    Q_ASSERT(mBsky);
    qDebug() << "Get list list model:" << id << "cursor:" << cursor;

    const auto* model = mListListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    if ((*model)->isGetFeedInProgress())
    {
        qDebug() << "Get list list still in progress";
        return;
    }

    const auto type = (*model)->getType();
    const auto& atId = (*model)->getAtId();
    const auto purpose = (*model)->getPurpose();
    qDebug() << "Get list list:" << atId << "type:" << int(type) << "purpose:" << purpose;

    switch (type)
    {
    case ListListModel::Type::LIST_TYPE_ALL:
        if ((*model)->needsMembershipInfo())
            getListListWithMembershipAll((*model)->getMemberCheckDid(), purpose, limit, maxPages, minEntries, cursor, id);
        else
            getListListAll(atId, purpose, limit, maxPages, minEntries, cursor, id);

        break;
    case ListListModel::Type::LIST_TYPE_BLOCKS:
        getListListBlocks(limit, maxPages, minEntries, cursor, id);
        break;
    case ListListModel::Type::LIST_TYPE_MUTES:
        getListListMutes(limit, maxPages, minEntries, cursor, id);
        break;
    case ListListModel::Type::LIST_TYPE_SAVED:
        break;
    case ListListModel::Type::LIST_TYPE_MEMBER_OF_LIST:
        getBacklinks()->getMemberOfListList(atId, purpose, maxPages, minEntries, cursor, id);
        break;
    }
}

void Skywalker::getListListAll(const QString& atId, QEnums::ListPurpose purpose, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    std::vector<ATProto::AppBskyGraph::ListPurpose> filterPurpose;

    switch (purpose)
    {
    case QEnums::LIST_PURPOSE_MOD:
    case QEnums::LIST_PURPOSE_CURATE:
        filterPurpose.push_back((ATProto::AppBskyGraph::ListPurpose)purpose);
        break;
    default:
        break;
    }

    auto* model = mListListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getLists(atId, filterPurpose, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            qDebug() << "getListListAll succeeded, id:" << modelId;
            const auto* model = mListListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);

                if (cursor.isEmpty())
                    (*model)->clear();

                const int added = (*model)->addLists(std::move(output->mLists), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getListListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getListListAll failed:" << error << " - " << msg;

            const auto* model = mListListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getListListWithMembershipAll(const QString& atId, QEnums::ListPurpose purpose, int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    qDebug() << "Get lists with membership:" << atId;
    std::vector<ATProto::AppBskyGraph::ListPurpose> filterPurpose;

    switch (purpose)
    {
    case QEnums::LIST_PURPOSE_MOD:
    case QEnums::LIST_PURPOSE_CURATE:
        filterPurpose.push_back((ATProto::AppBskyGraph::ListPurpose)purpose);
        break;
    default:
        break;
    }

    auto* model = mListListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getListsWithMembership(atId, filterPurpose, limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            qDebug() << "getListListWithMembershipAll succeeded, id:" << modelId;
            const auto* model = mListListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);

                if (cursor.isEmpty())
                    (*model)->clear();

                const int added = (*model)->addLists(std::move(output->mListsWithMembership), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getListListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getListListWithMembershipAll failed:" << error << " - " << msg;

            const auto* model = mListListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getListListBlocks(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    auto* model = mListListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getListBlocks(limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            const auto* model = mListListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);

                if (cursor.isEmpty())
                    (*model)->clear();

                const int added = (*model)->addLists(std::move(output->mLists), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getListListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getListListBlocks failed:" << error << " - " << msg;

            const auto* model = mListListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getListListMutes(int limit, int maxPages, int minEntries, const QString& cursor, int modelId)
{
    auto* model = mListListModels.get(modelId);

    if (model)
        (*model)->setGetFeedInProgress(true);

    mBsky->getListMutes(limit, StringUtils::makeOptionalString(cursor),
        [this, modelId, limit, maxPages, minEntries, cursor](auto output){
            const auto* model = mListListModels.get(modelId);

            if (model)
            {
                (*model)->setGetFeedInProgress(false);

                if (cursor.isEmpty())
                    (*model)->clear();

                const int added = (*model)->addLists(std::move(output->mLists), output->mCursor.value_or(""));
                const int toAdd = minEntries - added;

                if (toAdd > 0)
                    getListListNextPage(modelId, limit, maxPages - 1, toAdd);
            }
        },
        [this, modelId](const QString& error, const QString& msg){
            qDebug() << "getListListMutes failed:" << error << " - " << msg;

            const auto* model = mListListModels.get(modelId);

            if (model)
                (*model)->setGetFeedInProgress(false);

            emit statusMessage(mUserDid, msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void Skywalker::getListListNextPage(int id, int limit, int maxPages, int minEntries)
{
    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    const auto* model = mListListModels.get(id);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << id;
        return;
    }

    const QString& cursor = (*model)->getCursor();
    if (cursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        return;
    }

    getListList(id, limit, maxPages, minEntries, cursor);
}

int Skywalker::createListListModel(ListListModel::Type type, ListListModel::Purpose purpose, const QString& atId)
{
    qDebug() << "Create list list model";
    auto model = std::make_unique<ListListModel>(type, purpose, atId, mFavoriteFeeds, this, mUserDid, this);
    const int id = mListListModels.put(std::move(model));
    return id;
}

ListListModel* Skywalker::getListListModel(int id) const
{
    qDebug() << "Get list list model:" << id;
    auto* model = mListListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeListListModel(int id)
{
    qDebug() << "Remove list list model:" << id;
    mListListModels.remove(id);
}

BasicProfile Skywalker::getUser() const
{
    const BasicProfile profile = mUserProfile;
    return profile;
}

ContentGroup Skywalker::getContentGroup(const QString& did, const QString& labelId) const
{
    const auto* group = mContentFilter.getContentGroup(did, labelId);

    if (group)
        return *group;

    qWarning() << "Uknown label:" << labelId << "did:" << did;
    return ContentGroup(labelId, did);
}

QEnums::ContentVisibility Skywalker::getContentVisibility(const ContentLabelList& contentLabels, const BasicProfile& author) const
{
    const auto [visibility, _, __] = mContentFilter.getVisibilityAndWarning(author, contentLabels);
    return visibility;
}

QString Skywalker::getContentWarning(const ContentLabelList& contentLabels, const BasicProfile& author) const
{
    const auto [_, warning, __] = mContentFilter.getVisibilityAndWarning(author, contentLabels);
    return warning;
}

QString Skywalker::getContentLabelerDid(const ContentLabelList& contentLabels, const BasicProfile& author) const
{
    const auto [visibility, _, labelIndex] = mContentFilter.getVisibilityAndWarning(author, contentLabels);

    if (visibility == QEnums::CONTENT_VISIBILITY_SHOW)
        return {};

    if (labelIndex < 0 || labelIndex >= contentLabels.size())
        return {};

    return contentLabels[labelIndex].getDid();
}

const ContentGroupListModel* Skywalker::getGlobalContentGroupListModel()
{
    mGlobalContentGroupListModel = std::make_unique<ContentGroupListModel>(mContentFilter, "", this);
    mGlobalContentGroupListModel->setGlobalContentGroups();
    return mGlobalContentGroupListModel.get();
}

int Skywalker::createGlobalContentGroupListModel(const QString& listUri)
{
    auto model = std::make_unique<ContentGroupListModel>(mContentFilter, listUri, this);
    model->setGlobalContentGroups();
    connect(model.get(), &ContentGroupListModel::error, this, [this](QString error)
            { showStatusMessage(error, QEnums::STATUS_LEVEL_ERROR); });
    return mContentGroupListModels.put(std::move(model));
}

int Skywalker::createContentGroupListModel(const QString& labelerDid,
                                           const LabelerPolicies& policies,
                                           const QString& listUri)
{
    auto model = std::make_unique<ContentGroupListModel>(labelerDid, mContentFilter, listUri, this);
    model->setContentGroups(policies.getContentGroupList());
    connect(model.get(), &ContentGroupListModel::error, this, [this](QString error)
            { showStatusMessage(error, QEnums::STATUS_LEVEL_ERROR); });
    return mContentGroupListModels.put(std::move(model));
}

ContentGroupListModel* Skywalker::getContentGroupListModel(int id) const
{
    qDebug() << "Get content group model:" << id;
    auto* model = mContentGroupListModels.get(id);
    return model ? model->get() : nullptr;
}

void Skywalker::removeContentGroupListModel(int id)
{
    qDebug() << "Remove content group model:" << id;
    mContentGroupListModels.remove(id);
}

void Skywalker::saveGlobalContentFilterPreferences()
{
    Q_ASSERT(mGlobalContentGroupListModel);

    if (!mGlobalContentGroupListModel)
    {
        qWarning() << "No filter preferences to save";
        return;
    }

    saveContentFilterPreferences(mGlobalContentGroupListModel.get());
}

void Skywalker::saveContentFilterPreferences(ContentGroupListModel* model)
{
    Q_ASSERT(model);
    if (!model)
        return;

    qDebug() << "Save label preferences, labeler DID:" << model->getLabelerDid() << "list:" << model->getListUri();

    if (!model->isModified(mUserPreferences))
    {
        qDebug() << "Filter preferences not modified.";
        return;
    }

    if (model->hasListPrefs())
    {
        model->saveToContentFilter();
        emit mContentFilter.contentGroupsChanged(model->getListUri());
        return;
    }

    auto prefs = mUserPreferences;
    model->saveTo(prefs);
    saveUserPreferences(prefs, [this]{
        initLabelers();
        emit mContentFilter.contentGroupsChanged("");
    });
}

ATProto::ProfileMaster& Skywalker::getProfileMaster()
{
    Q_ASSERT(mBsky);

    if (!mProfileMaster)
        mProfileMaster = std::make_unique<ATProto::ProfileMaster>(*mBsky);

    return *mProfileMaster;
}

EditUserPreferences* Skywalker::getEditUserPreferences()
{
    qDebug() << "Get edit user preferences";
    Q_ASSERT(mBsky);
    const auto* session = mBsky->getSession();
    Q_ASSERT(session);

    if (!session)
    {
        qWarning() << "Session missing.";
        return nullptr;
    }

    mEditUserPreferences = std::make_unique<EditUserPreferences>(this);
    mEditUserPreferences->setEmail(session->mEmail.value_or(""));
    mEditUserPreferences->setEmailConfirmed(session->mEmailConfirmed);
    mEditUserPreferences->setEmailAuthFactor(session->mEmailAuthFactor);
    mEditUserPreferences->setDID(mUserDid);
    mEditUserPreferences->setAutomatedAccount(mUserProfile.hasAutomationLabel());
    mEditUserPreferences->setLoggedOutVisibility(mLoggedOutVisibility);
    mEditUserPreferences->setUserPreferences(mUserPreferences);

    if (mChat)
    {
        mEditUserPreferences->setAllowIncomingChat(mChat->getAllowIncomingChat());
        mEditUserPreferences->setAllowGroupInvites(mChat->getAllowGroupInvites());
    }

    if (session->getPDS())
    {
        const QUrl url(*session->getPDS());
        mEditUserPreferences->setPDS(url.host());
    }
    else
    {
        mEditUserPreferences->setPDS(mBsky->getPDS());
    }

    return mEditUserPreferences.get();
}

void Skywalker::saveUserPreferences()
{
    Q_ASSERT(mBsky);
    Q_ASSERT(mEditUserPreferences);

    if (!mEditUserPreferences)
    {
        qWarning() << "No preferences to save";
        return;
    }

    saveLoggedOutvisibility();
    saveAutomatedAccount();

    const auto allowIncomingChat = mEditUserPreferences->getAllowIncomingChat();
    const auto allowGroupInvites = mEditUserPreferences->getAllowGroupInvites();

    if (allowIncomingChat != mChat->getAllowIncomingChat() || allowGroupInvites != mChat->getAllowGroupInvites())
        mChat->updateSettings(allowIncomingChat, allowGroupInvites);

    if (!mEditUserPreferences->isModified())
    {
        qDebug() << "User preferences not modified.";
        return;
    }

    auto prefs = mUserPreferences;
    mEditUserPreferences->saveTo(prefs);
    saveUserPreferences(prefs);
    mEditUserPreferences = nullptr;
}

void Skywalker::saveLoggedOutvisibility()
{
    Q_ASSERT(mEditUserPreferences);
    const bool loggedOutVisibility = mEditUserPreferences->getLoggedOutVisiblity();

    if (loggedOutVisibility != mLoggedOutVisibility)
    {
        getProfileMaster().setLoggedOutVisibility(mUserDid, loggedOutVisibility,
            [this, loggedOutVisibility]{
                mLoggedOutVisibility = loggedOutVisibility;
            },
            [this](const QString& error, const QString& msg){
                qWarning() << error << " - " << msg;
                emit statusMessage(mUserDid, tr("Failed to change logged-out visibility: ") + msg, QEnums::STATUS_LEVEL_ERROR);
            });
    }
}

void Skywalker::saveAutomatedAccount()
{
    Q_ASSERT(mEditUserPreferences);
    const bool automated = mEditUserPreferences->isAutomatedAccount();

    if (automated == mUserProfile.hasAutomationLabel())
        return;

    if (automated)
    {
        getProfileMaster().addSelfLabel(mUserDid, ContentFilter::AUTOMATION_LABEL_ID,
            [this]{
                qDebug() << "Automation label added";
                mUserProfile.setAutomationLabel(true);
                AuthorCache::instance().setUser(mUserProfile);

                makeLocalModelChange(
                    [this](LocalProfileChanges* model){ model->updateProfile(mUserProfile); });

                emit userChanged();
            },
            [this](const QString& error, const QString& msg){
                qWarning() << error << " - " << msg;
                emit statusMessage(mUserDid, tr("Failed to set automation label: ") + msg, QEnums::STATUS_LEVEL_ERROR);
            });
    }
    else
    {
        getProfileMaster().removeSelfLabel(mUserDid, ContentFilter::AUTOMATION_LABEL_ID,
            [this]{
                qDebug() << "Automation label removed";
                mUserProfile.setAutomationLabel(false);
                AuthorCache::instance().setUser(mUserProfile);

                makeLocalModelChange(
                    [this](LocalProfileChanges* model){ model->updateProfile(mUserProfile); });

                emit userChanged();
            },
            [this](const QString& error, const QString& msg){
                qWarning() << error << " - " << msg;
                emit statusMessage(mUserDid, tr("Failed to remove automation label: ") + msg, QEnums::STATUS_LEVEL_ERROR);
            });
    }
}

BookmarksModel* Skywalker::createBookmarksModel()
{
    mBookmarksModel = std::make_unique<BookmarksModel>(
        mUserDid, mContentFilter, mMutedWords, *mFocusHashtags, mSeenHashtags,
        &mUserSettings, this);

    return mBookmarksModel.get();
}

BookmarksModel* Skywalker::getBookmarksModel()
{
    return mBookmarksModel.get();
}

void Skywalker::deleteBookmarksModel()
{
    mBookmarksModel = nullptr;
}

DraftPostsModel::Ptr Skywalker::createDraftPostsModel()
{
    return std::make_unique<DraftPostsModel>(
        mUserDid, mContentFilterShowAll, mMutedWordsNoMutes, *mFocusHashtags,
        mSeenHashtags, &mUserSettings, this);
}



void Skywalker::updateUser(const QString& did, const QString& host)
{
    mUserDid = did;
    mUserSettings.addUser(did, host);
    mUserSettings.setActiveUserDid(did);
}

std::optional<ATProto::ComATProtoServer::Session> Skywalker::getSavedSession() const
{
    const QString did = mUserSettings.getActiveUserDid();
    return mUserSettings.getSavedSession(did);
}

void Skywalker::saveSyncTimestamp(int postIndex, int offsetY)
{
    if (postIndex < 0 || postIndex >= mTimelineModel.rowCount())
    {
        qWarning() << "Invalid index:" << postIndex << "size:" << mTimelineModel.rowCount();
        return;
    }

    const auto& post = mTimelineModel.getPost(postIndex);
    mUserSettings.saveSyncTimestamp(mUserDid, post.getTimelineTimestamp());
    mUserSettings.saveSyncCid(mUserDid, post.getCid());
    mUserSettings.saveSyncOffsetY(mUserDid, offsetY);
}

void Skywalker::saveFeedSyncTimestamp(AbstractPostFeedModel& model, const QString& feedUri, int postIndex, int offsetY)
{
    if (postIndex < 0 || postIndex >= model.rowCount())
    {
        qWarning() << "Invalid index:" << postIndex << "size:" << model.rowCount() << feedUri;
        return;
    }

    const auto* post = &model.getPost(postIndex);

    while (post->skipChronoCheck())
    {
        postIndex = model.nextPostVisibleIndex(postIndex);

        if (postIndex < 0 || postIndex >= model.rowCount())
        {
            qWarning() << "Cannot find post for chrono check:" << model.rowCount() << feedUri;
            return;
        }

        post = &model.getPost(postIndex);
        offsetY = 0;
    }

    Q_ASSERT(post);
    qDebug() << "Save feed sync:" << feedUri << "index:" << postIndex << "offsetY:" << offsetY << "timestamp:" << post->getTimelineTimestamp() << "cid:" << post->getCid();

    mUserSettings.saveFeedSyncTimestamp(mUserDid, feedUri, post->getTimelineTimestamp());
    mUserSettings.saveFeedSyncCid(mUserDid, feedUri, post->getCid());
    mUserSettings.saveFeedSyncOffsetY(mUserDid, feedUri, offsetY);
}

void Skywalker::saveSearchFeedSyncTimestamp(AbstractPostFeedModel& model, const QString& searchKey, int postIndex, int offsetY)
{
    if (postIndex < 0 || postIndex >= model.rowCount())
    {
        qWarning() << "Invalid index:" << postIndex << "size:" << model.rowCount() << searchKey;
        return;
    }

    const Post& post = model.getPost(postIndex);
    qDebug() << "Save feed sync:" << searchKey << "index:" << postIndex << "offsetY:" << offsetY << "timestamp:" << post.getTimelineTimestamp() << "cid:" << post.getCid();

    mUserSettings.saveSearchFeedSyncTimestamp(mUserDid, searchKey, post.getTimelineTimestamp());
    mUserSettings.saveSearchFeedSyncCid(mUserDid, searchKey, post.getCid());
    mUserSettings.saveSearchFeedSyncOffsetY(mUserDid, searchKey, offsetY);
}

Chat* Skywalker::getChat()
{
    return mChat.get();
}

Bookmarks* Skywalker::getBookmarks()
{
    if (!mBookmarks)
    {
        mBookmarks = std::make_unique<Bookmarks>(this);
        mBookmarks->setSkywalker(this);
    }

    return mBookmarks.get();
}

void Skywalker::shareImage(const QString& contentUri, const QString& text)
{
    if (!FileUtils::checkReadMediaPermission())
    {
        showStatusMessage(tr("No permission to access images."), QEnums::STATUS_LEVEL_ERROR);
        return;
    }

    int fd = FileUtils::openContentUri(contentUri, FileUtils::FileMode::READ_ONLY);
    auto [img, gifTempFileName, error] = PhotoPicker::readImageFd(fd);

    if (img.isNull())
    {
        showStatusMessage(error, QEnums::STATUS_LEVEL_ERROR);
        return;
    }

    auto* imgProvider = SharedImageProvider::getProvider(SharedImageProvider::SHARED_IMAGE);
    const QString source = imgProvider->addImage(img);
    emit sharedImageReceived(source, gifTempFileName, text);
}

void Skywalker::shareVideo(const QString& contentUri, const QString& text)
{
    if (!FileUtils::checkReadMediaPermission())
    {
        showStatusMessage(tr("No permission to access video."), QEnums::STATUS_LEVEL_ERROR);
        return;
    }

    // NOTE: the content-URI may point to another video container than mp4, but creating
    // a temp file with mp4-extension seems to work fine for other containers, e.g. webm
    int fd = FileUtils::openContentUri(contentUri, FileUtils::FileMode::READ_ONLY);
    auto video = FileUtils::createTempFile(fd, "mp4");

    if (!video)
    {
        showStatusMessage(tr("Could not open video."), QEnums::STATUS_LEVEL_ERROR);
        return;
    }

    const QString tmpFilePath = video->fileName();
    QUrl url = QUrl::fromLocalFile(tmpFilePath);
    TempFileHolder::instance().put(std::move(video));
    emit sharedVideoReceived(url, text);
}

ShareUtils* Skywalker::getShareUtils()
{
    if (!mShareUtils)
    {
        mShareUtils = std::make_unique<ShareUtils>(this);
        mShareUtils->setSkywalker(this);
    }

    return mShareUtils.get();
}

VerificationUtils* Skywalker::getVerificationUtils()
{
    if (!mVerificationUtils)
    {
        auto* constellation = getConstellation();
        mVerificationUtils = std::make_unique<VerificationUtils>(*constellation, this);
        mVerificationUtils->setSkywalker(this);
    }

    return mVerificationUtils.get();
}

void Skywalker::showStatusMessage(const QString& msg, QEnums::StatusLevel level, int seconds)
{
    emit statusMessage(mUserDid, msg, level, seconds);
}

void Skywalker::clearStatusMessage()
{
    emit statusClear();
}

// NOTE:
// Qt sometimes delivers state changes in the wrong order, e.g. first Active and then Suspended
// when you suspend the app and quickly wake it up again. The actual state on the QGuiApplication
// seems to be correct.
void Skywalker::handleAppStateChange(Qt::ApplicationState state)
{
    auto* app = (QGuiApplication*)QGuiApplication::instance();
    Q_ASSERT(app);

    if (!app)
    {
        qWarning() << "No app instance";
        return;
    }

    const auto currentState = app->applicationState();

    qDebug() << "State change:" << state << "current:" << currentState << "app:" << mAppState;

    if (state != currentState)
        qWarning() << "Changed state:" << state << "different from current:" << currentState;

    if (mAppState == currentState)
    {
        qDebug() << "App state not changed:" << mAppState;
        return;
    }

    mAppState = currentState;

    switch (currentState)
    {
    case Qt::ApplicationSuspended:
        pauseApp();
        break;
    case Qt::ApplicationActive:
        OffLineMessageChecker::forceStop();
        OffLineMessageChecker::waitForStop([this]{ resumeApp(); });
        break;
    default:
        break;
    };
}

void Skywalker::pauseApp()
{
    qDebug() << "Pause app";

    if (mBsky && mBsky->getSession())
    {
        // Make sure tokens are saved as the offline message checker needs them
        // Also timeline sync timestamps should be saved for sync'ing on startup
        mUserSettings.saveSession(*mBsky->getSession());
        mUserSettings.sync();
    }

    mSessionManager.pause();

    saveHashtags();
    mUserSettings.setOfflineMessageCheckTimestamp(QDateTime{});
    mUserSettings.setOfflineChatCheckRev(mUserDid, mChat->getLastRev());
    mUserSettings.setOfflineJoinRequestCheck(mUserDid, QDateTime::currentDateTime());

    // If convos are not loaded, we do not have the last rev to check for new messages.
    mUserSettings.setCheckOfflineChat(mUserDid, mChat->convosLoaded());

    mUserSettings.resetNextNotificationId();
    mUserSettings.sync();

    if (mVerificationUtils)
        mVerificationUtils->saveCache();

    OffLineMessageChecker::start(mUserSettings.getNotificationsWifiOnly());

    if (mTimelineUpdateTimer.isActive())
    {
        qDebug() << "Pause timeline auto update";
        stopTimelineAutoUpdate();
        stopRefreshTimers();
        mTimelineUpdatePaused = QDateTime::currentDateTimeUtc();
    }

    mChat->pause();
    mFollowsActivityStore.pause();

    emit appPaused();
}

void Skywalker::resumeApp()
{
    qDebug() << "Resume app";

    // Make sure any settings changed by the offline checker are reloaded!
    mUserSettings.sync();

    if (mUserDid.isEmpty())
    {
        qDebug() << "No user active";
        emit appResumed();
        return;
    }

    mSessionManager.resume();

    if (mTimelineUpdatePaused.isNull())
    {
        qDebug() << "Timeline update was not paused.";
        emit appResumed();
        return;
    }

    const auto pauseInterval = QDateTime::currentDateTimeUtc() - mTimelineUpdatePaused;
    mTimelineUpdatePaused = {};
    const auto lastSyncTimestamp = mUserSettings.getSyncTimestamp(mUserDid);
    const auto lastSyncCid = mUserSettings.getSyncCid(mUserDid);
    const int lastSyncOffsetY = mUserSettings.getSyncOffsetY(mUserDid);
    const int lastSyncIndex = mTimelineModel.findTimestamp(lastSyncTimestamp, lastSyncCid);
    qDebug() << "Pause interval:" << pauseInterval << "last sync:" << lastSyncTimestamp << lastSyncCid << "index:" << lastSyncIndex;

    mBsky->autoRefreshSession([this, pauseInterval, lastSyncTimestamp, lastSyncCid, lastSyncOffsetY, lastSyncIndex]{
        startRefreshTimers();
        startTimelineAutoUpdate();
        if (pauseInterval > 60s)
        {
            updateTimeline(5, 100, [this, lastSyncTimestamp, lastSyncCid, lastSyncOffsetY, lastSyncIndex](bool gapFilled){
                // If a gap was filled, then mulitple pages have been prepended to the timeline.
                // That may cause the position to get lost due to scrolling on prepends when the
                // position was near the top when the app was paused.
                // Signal that the update is finished so th GUI can reposition.
                if (gapFilled && lastSyncIndex <= 5)
                {
                    const int newSyncIndex = mTimelineModel.findTimestamp(lastSyncTimestamp, lastSyncCid);
                    emit timelineResumed(newSyncIndex, lastSyncOffsetY);
                }
            });
        }

        mChat->resume();
        mFollowsActivityStore.resume();

        emit appResumed();
    });
}

bool Skywalker::appIsPaused() const
{
    return !mTimelineUpdatePaused.isNull();
}

// Waiting for app to resume avoids Invalid Token errors when the
// token refreshes from the Offline Message Checker are not sync'ed yet.
void Skywalker::callWhenRunning(const std::function<void()>& cb)
{
    if (!appIsPaused())
    {
        cb();
        return;
    }

    qDebug() << "App is paused, wait till resumed.";

    connect(this, &Skywalker::appResumed, this,
        [cb]{
            qDebug() << "App resumed. Callback now.";
            cb();
        },
        Qt::SingleShotConnection);
}

void Skywalker::updateTimeline(int autoGapFill, int pageSize, const updateTimelineCb& cb)
{
    qDebug() << "Update timeline, autoGapFill:" << autoGapFill << "pageSize:" << pageSize;
    getTimelinePrepend(autoGapFill, pageSize, cb);

    // Update age on all feeds, so even the feeds that do not auto update show
    // reasonable post ages.
    updatePostIndexedSecondsAgo();
}

void Skywalker::setAnniversaryDate()
{
    Q_ASSERT(!mUserProfile.isNull());
    const auto createdAt = mUserProfile.getCreatedAt();

    if (createdAt.isValid())
    {
        qDebug() << "First appearance set from createdAt:" << createdAt;
        mAnniversary.setFirstAppearance(createdAt);
        checkAnniversary();
        return;
    }

    qDebug() << "Get first appearance from PLC directory";
    mPlcDirectory->getFirstAppearance(mUserProfile.getDid(),
        [this](QDateTime appearance){
            mAnniversary.setFirstAppearance(appearance);
            checkAnniversary();
        },
        {});
}

void Skywalker::checkAnniversary()
{
    if (!mTimelineSynced)
    {
        qDebug() << "Timeline not synced";
        return;
    }

    if (mAnniversary.checkAnniversary())
        emit anniversary();
}

void Skywalker::checkDraftOrphanedMedia()
{
    const QDateTime lastCheck = mUserSettings.getLastDraftOrphanCheck(mUserDid);

    if (lastCheck.isValid())
    {
        const auto dt = QDateTime::currentDateTime() - lastCheck;
        qDebug() << "Last check:" << lastCheck.toString() << dt / 1h << "hours ago";

        if (dt < 24h)
            return;
    }

    auto checker = std::make_shared<DraftOrphanedMediaChecker>(mUserDid, mBsky);
    checker->start([this, checker]{
        qDebug() << "Finished draft orphaned media check";
        mUserSettings.updateLastDraftOrphanCheck(mUserDid);
    });
}

void Skywalker::updateServiceAppView(const QString& did)
{
    if (mBsky && mBsky->getSessionDid() == did)
        mBsky->setServiceAppView(mUserSettings.getServiceAppView(did));
}

void Skywalker::updateServiceChat(const QString& did)
{
    if (mBsky && mBsky->getSessionDid() == did)
        mBsky->setServiceChat(mUserSettings.getServiceChat(did));
}

void Skywalker::updateServiceVideoHost(const QString& did)
{
    if (mBsky && mBsky->getSessionDid() == did)
        mBsky->setServiceHostVideo(mUserSettings.getServiceVideoHost(did));
}

void Skywalker::updateServiceVideoDid(const QString& did)
{
    if (mBsky && mBsky->getSessionDid() == did)
        mBsky->setServiceDidVideo(mUserSettings.getServiceVideoDid(did));
}

void Skywalker::updateServiceModeration(const QString& did)
{
    if (mBsky && mBsky->getSessionDid() == did)
        mBsky->setServiceModeration(mUserSettings.getServiceModeration(did));
}

void Skywalker::updateGlobalFeedOrder()
{
    mTimelineModel.setReverseFeed(mUserSettings.getReverseTimeline(mUserDid));

    for (auto& [_,model] : mPostFeedModels.items())
    {
        const QString uri = model->getFeedUri();
        model->setReverseFeed(mUserSettings.getFeedReverse(mUserDid, uri));
    }

    for (auto& [_,model] : mSearchPostFeedModels.items())
    {
        const QString key = model->getSearchKey();
        model->setReverseFeed(mUserSettings.getSearchFeedReverse(mUserDid, key));
    }
}

void Skywalker::updateContentFilterStats()
{
    const bool contentFilterStatsEnabled = mUserSettings.getContentFilterStatsEnabled();
    mTimelineModel.setContentFilterStatsEnabled(contentFilterStatsEnabled);

    for (auto& [_,model] : mPostFeedModels.items())
        model->setContentFilterStatsEnabled(contentFilterStatsEnabled);

    for (auto& [_,model] : mSearchPostFeedModels.items())
        model->setContentFilterStatsEnabled(contentFilterStatsEnabled);
}

void Skywalker::handleShowLink(const QString& url)
{
    if (url.startsWith(OAuthController::REDIRECT_URL))
    {
        qDebug() << "OAuth callback:" << url;

        if (mOAuthController)
            mOAuthController->redirect(url);
        else
            qWarning() << "No OAuth controller for callback:" << url;
    }
    else
    {
        qDebug() << "Show link:" << url;
        emit showLinkReceived(url);
    }
}

ATProto::PostMaster* Skywalker::postMaster()
{
    if (!mPostMaster)
    {
        Q_ASSERT(mBsky);

        if (mBsky)
            mPostMaster = std::make_unique<ATProto::PostMaster>(*mBsky);
        else
            qWarning() << "Bsky client not yet created";
    }

    return mPostMaster.get();
}

ForYou* Skywalker::getForYou()
{
    if (!mForYou)
    {
        mForYou = std::make_unique<ForYou>(NetworkHolder::network());
        mForYou->setSkywalker(this);
    }

    return mForYou.get();
}

Constellation* Skywalker::getConstellation()
{
    if (!mConstellation)
        mConstellation = std::make_unique<Constellation>(NetworkHolder::network());

    return mConstellation.get();
}

Backlinks* Skywalker::getBacklinks()
{
    if (!mBacklinks)
    {
        auto* constellation = getConstellation();
        mBacklinks = std::make_unique<Backlinks>(*constellation, this);
        mBacklinks->setSkywalker(this);
    }

    return mBacklinks.get();
}

AtmoRsvpUtils* Skywalker::getAtmoRsvpUtils()
{
    if (!mAtmoRsvpUtils)
    {
        mAtmoRsvpUtils = std::make_unique<AtmoRsvpUtils>(this);
        mAtmoRsvpUtils->setSkywalker(this);
    }

    return mAtmoRsvpUtils.get();
}

void Skywalker::signOut()
{
    if (mUserDid.isEmpty())
    {
        qDebug() << "No user signed in";
        return;
    }

    qDebug() << "Sign out:" << mUserDid;
    Q_ASSERT(mPostThreadModels.empty());
    Q_ASSERT(mAuthorFeedModels.empty());
    Q_ASSERT(mSearchPostFeedModels.empty());
    Q_ASSERT(mAuthorListModels.empty());
    Q_ASSERT(mListListModels.empty());
    Q_ASSERT(mFeedListModels.empty());
    Q_ASSERT(mStarterPackListModels.empty());
    Q_ASSERT(mPostFeedModels.empty());
    Q_ASSERT(mOzoneReportListModels.empty());

    mSignOutInProgress = true;
    saveHashtags();

    if (mBsky && mBsky->getSession())
    {
        mUserSettings.saveSession(*mBsky->getSession());
        mBsky->clearSession();
    }

    mUserSettings.sync();
    mSessionManager.saveTokens();

    if (mVerificationUtils)
    {
        mVerificationUtils->saveCache();
        mVerificationUtils = nullptr;
    }

    mBacklinks = nullptr;
    mAtmoRsvpUtils = nullptr;
    mPostMaster = nullptr;

    stopTimelineAutoUpdate();
    stopRefreshTimers();
    mSessionManager.clear();
    mTimelineUpdatePaused = {};
    mPostThreadModels.clear();
    mAuthorFeedModels.clear();
    mSearchPostFeedModels.clear();
    mAuthorListModels.clear();
    mListListModels.clear();
    mFeedListModels.clear();
    mStarterPackListModels.clear();
    mPostFeedModels.clear();
    mContentGroupListModels.clear();
    mOzoneReportListModels.clear();
    mOzoneSubjectListModels.clear();
    mNotificationListModel.clear();
    mMentionListModel.clear();
    mChat->reset();
    mBookmarks = nullptr;
    mUserPreferences = ATProto::UserPreferences();
    mProfileMaster = nullptr;
    mEditUserPreferences = nullptr;
    mGlobalContentGroupListModel = nullptr;
    mTimelineModel.reset();
    mUserDid.clear();
    mUserProfile = {};
    mOzoneInbox->clear();
    mAnniversary.setFirstAppearance({});
    mLoggedOutVisibility = true;
    mFollowsActivityStore.clear();
    mMutedReposts.clear();
    mTimelineHide.clear();
    mContentFilterPolicies.clear();
    setUnreadNotificationCount(0);
    mBookmarksModel = nullptr;
    mMutedWords.clear();
    mFocusHashtags->clear();
    mUserHashtags.clear();
    mSeenHashtags.clear();
    mFavoriteFeeds.clear();
    mContentFilter.clear();
    mUserSettings.reset();
    mTimelineSynced = false;
    setAutoUpdateTimelineInProgress(false);
    setGetTimelineInProgress(false);
    setGetPostThreadInProgress(false);

    mSignOutInProgress = false;

    emit bskyClientDeleted();
    emit signedOut();
}

}
