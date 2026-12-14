// Copyright (C) 2024 Michel de Boer
// License: GPLv3
#include "offline_message_checker.h"
#include "notification.h"
#include "oauth_controller.h"
#include "photo_picker.h"
#include "skywalker.h"

#ifdef Q_OS_ANDROID
#include "android_utils.h"
#include "jni_utils.h"
#include <QJniObject>
#include <QTimer>
#include <QHostInfo>
#endif

#include <sky_tools/app_definitions.h>
#include <ranges>

using namespace std::chrono_literals;

namespace {
constexpr char const* CHANNEL_POST = "CHANNEL_POST";
constexpr char const* CHANNEL_LIKE = "CHANNEL_LIKE";
constexpr char const* CHANNEL_REPOST = "CHANNEL_REPOST";
constexpr char const* CHANNEL_FOLLOW = "CHANNEL_FOLLOW";
constexpr char const* CHANNEL_CHAT = "CHANNEL_CHAT";
constexpr char const* CHANNEL_VERIFICATION = "CHANNEL_VERIFICATION";
constexpr char const* CHANNEL_ACTIVITY_SUBSCRIPTION = "CHANNEL_ACTIVIY_SUBSCRIPTION";

constexpr int EXIT_OK = 0;
constexpr int EXIT_RETRY = -1;
constexpr int EXIT_FAILED = -2;
constexpr int EXIT_NETWORK_FAILURE = -10;
}

#if defined(Q_OS_ANDROID)
JNIEXPORT int JNICALL Java_com_gmail_mfnboer_NewMessageChecker_checkNewMessages(JNIEnv* env, jobject newMessageChecker, jstring jSettingsFileName, jstring jLibDir)
{
    static QMutex mutex;
    QMutexLocker locker(&mutex);

    qSetMessagePattern("%{time HH:mm:ss.zzz} %{type} %{function}'%{line} %{message}");
    qDebug() << "CHECK NEW MESSAGES START";

    const char* settingsFileName = (*env).GetStringUTFChars(jSettingsFileName, nullptr);

    if (!settingsFileName)
    {
        qWarning() << "Settings file name missing";
        return EXIT_OK;
    }

    const char* libDir = (*env).GetStringUTFChars(jLibDir, nullptr);

    if (!libDir)
    {
        qWarning() << "Library directory missing";
        return EXIT_OK;
    }

    // This makes networking work???
    // Somehow Qt fails to find this class if we don't do this lookup.
    QJniEnvironment jniEnv;
    const char* qtNetworkClassName = "org/qtproject/qt/android/network/QtNetwork";
    jclass qtNetworkClass = jniEnv.findClass(qtNetworkClassName);

    if (!qtNetworkClass)
    {
        qWarning() << "Cannot load:" << qtNetworkClassName;
        return EXIT_OK;
    }

    // Need to load our own classes oursevers
    const char* keystoreHelperClassName = "eu/thereforeiam/atproto/KeystoreHelper";
    jclass keystoreHelperClass = jniEnv.findClass(keystoreHelperClassName);

    if (!keystoreHelperClass)
    {
        qWarning() << "Cannot load:" << keystoreHelperClassName;
        return EXIT_OK;
    }

    std::unique_ptr<QCoreApplication> app;
    std::unique_ptr<QEventLoop> eventLoop;
    std::unique_ptr<Skywalker::OffLineMessageChecker> checker;

    if (!QCoreApplication::instance())
    {
        qDebug() << "Start core app";
        QCoreApplication::addLibraryPath(libDir);
        int argc = 1;
        const char* argv[] = {Skywalker::Skywalker::APP_NAME, NULL};
        app = std::make_unique<QCoreApplication>(argc, (char**)argv);
        qDebug() << "LIBS:" << app->libraryPaths();

        // Pass explicit file name as Qt does not know the app data path when running in
        // a background task.
        checker = std::make_unique<Skywalker::OffLineMessageChecker>(settingsFileName, app.get());
    }
    else
    {
        qDebug() << "App still running";
        eventLoop = std::make_unique<QEventLoop>();
        checker = std::make_unique<Skywalker::OffLineMessageChecker>(settingsFileName, eventLoop.get());
    }

    int exitCode = checker->check(newMessageChecker);

    (*env).ReleaseStringUTFChars(jSettingsFileName, settingsFileName);
    (*env).ReleaseStringUTFChars(jLibDir, libDir);
    qDebug() << "CHECK NEW MESSAGES END:" << exitCode;

    return exitCode;
}
#endif

namespace Skywalker {

bool OffLineMessageChecker::sNotificationPermissionGranted = false;
UserSettings* OffLineMessageChecker::sUserSettings = nullptr;
OffLineMessageChecker::StoppedCb OffLineMessageChecker::sStoppedCb;
QTimer OffLineMessageChecker::sWaitForStopTimer;

const std::vector<NotificationChannel> OffLineMessageChecker::NOTIFCATION_CHANNELS = {
    {
        CHANNEL_POST,
        QObject::tr("Posts"),
        QObject::tr("Replies to your posts, mentions and quoted posts")
    },
    {
        CHANNEL_LIKE,
        QObject::tr("Likes"),
        QObject::tr("Likes on your posts")
    },
    {
        CHANNEL_REPOST,
        QObject::tr("Reposts"),
        QObject::tr("Reposts of your posts")
    },
    {
        CHANNEL_FOLLOW,
        QObject::tr("Follows"),
        QObject::tr("New followers")
    },
    {
        CHANNEL_CHAT,
        QObject::tr("Direct messages"),
        QObject::tr("New direct messages")
    },
    {
        CHANNEL_VERIFICATION,
        QObject::tr("Verification"),
        QObject::tr("Changes in your verification status")
    },
    {
        CHANNEL_ACTIVITY_SUBSCRIPTION,
        QObject::tr("Activity subscriptions"),
        QObject::tr("Posts from users you subscribed to")
    }
};

OffLineMessageChecker::OffLineMessageChecker(const QString& settingsFileName, QCoreApplication* backgroundApp) :
    mNetwork(new QNetworkAccessManager(this)),
    mBackgroundApp(backgroundApp),
    mUserSettings(settingsFileName),
    mImageReader(mNetwork),
    mContentFilterPolicies(this),
    mContentFilter(mUserDid, mContentFilterPolicies, mUserPreferences, &mUserSettings),
    mNotificationListModel(mContentFilter, mMutedWords, nullptr, mUserDid)
{
    initNetwork();
    mNotificationListModel.enableRetrieveNotificationPosts(false);
}

OffLineMessageChecker::OffLineMessageChecker(const QString& settingsFileName, QEventLoop* eventLoop) :
    mNetwork(new QNetworkAccessManager(this)),
    mEventLoop(eventLoop),
    mUserSettings(settingsFileName),
    mImageReader(mNetwork),
    mContentFilterPolicies(this),
    mContentFilter(mUserDid, mContentFilterPolicies, mUserPreferences, &mUserSettings),
    mNotificationListModel(mContentFilter, mMutedWords, nullptr, mUserDid)
{
    initNetwork();
    mNotificationListModel.enableRetrieveNotificationPosts(false);
}

void OffLineMessageChecker::initNetwork()
{
    qDebug() << "Initialize network";
    Q_ASSERT(mNetwork);
    mNetwork->setAutoDeleteReplies(true);
    mNetwork->setTransferTimeout(30000);
}

void OffLineMessageChecker::reset()
{
    mNotificationListModel.clear();
}

int OffLineMessageChecker::startEventLoop()
{
    qDebug() << "Starting event loop";

    if (mBackgroundApp)
        return mBackgroundApp->exec();
    else if (mEventLoop)
        return mEventLoop->exec();

    return EXIT_OK;
}

void OffLineMessageChecker::exit(int exitCode)
{
    qDebug() << "Exit:" << exitCode;

    if (mBackgroundApp)
        mBackgroundApp->exit(exitCode);
    else if (mEventLoop)
        mEventLoop->exit(exitCode);
}

#if defined(Q_OS_ANDROID)
int OffLineMessageChecker::check(jobject newMessageChecker)
{
    const auto timestamp = mUserSettings.getOfflineMessageCheckTimestamp();
    qDebug() << "Previous check:" << timestamp;

    mUserSettings.setOfflineMessageCheckTimestamp(QDateTime::currentDateTime());
    mUserSettings.setOfflineMessageCheckRunning(true);

    const QString activeDid = mUserSettings.getActiveUserDid();
    int exitStatus = check(newMessageChecker, activeDid);

    // The active user should succeed. If not, then most likely there is
    // a network issue. Do not try other accounts. Wait for task retry.
    if (exitStatus != EXIT_OK)
    {
        mUserSettings.setOfflineMessageCheckRunning(false);
        return exitStatus;
    }

    if (mUserSettings.getNotificationsForAllAccounts(activeDid))
    {

        const auto dids = mUserSettings.getUserDidList();

        for (const auto& did : dids)
        {
            if (did != activeDid)
                check(newMessageChecker, did);
        }
    }

    mUserSettings.setOfflineMessageCheckRunning(false);

    // We don't care if the check for the other users failed.
    // If the active user check succeeded, we consider the task complete.
    return EXIT_OK;
}

int OffLineMessageChecker::check(jobject newMessageChecker, const QString& did)
{
    reset();
    int exitStatus = EXIT_OK;

    // The network is not always available in a background task for some reason ???
    // Retry few times.
    for (int i = 0; i < 8; ++i)
    {
        if (isStopped(newMessageChecker))
        {
            qDebug() << "Worker is stopped";
            return EXIT_FAILED;
        }

        qDebug() << "Attempt:" << i + 1 << did;
        QTimer::singleShot(0, &mPresence, [this, did]{ resumeSession(did); });
        exitStatus = startEventLoop();
        qDebug() << "Event loop exit:" << exitStatus << "did:" << did;

        if (exitStatus == EXIT_OK)
            break;

        if (exitStatus == EXIT_RETRY)
            break;

        if (exitStatus == EXIT_NETWORK_FAILURE)
        {
            exitStatus = EXIT_RETRY;
            std::this_thread::sleep_for(500ms);
        }
        else
        {
            qWarning() << "Unknown exit status:" << exitStatus;
            break;
        }
    }

    return exitStatus;
}

bool OffLineMessageChecker::isStopped(jobject newMessageChecker)
{
    QJniObject jNewMessageChecker(newMessageChecker);
    const auto stopped = jNewMessageChecker.callMethod<jboolean>("isStopped", "()Z");
    qDebug() << "Checker stopped:" << (bool)stopped;
    return (bool)stopped;
}
#endif

void OffLineMessageChecker::createNotification(const QString channelId, const BasicProfile& author, const QString& msg, const QDateTime& when, IconType iconType)
{
    qDebug() << "Create notification:" << msg;

#if defined(Q_OS_ANDROID)
    QJniEnvironment env;
    QJniObject jChannelId = QJniObject::fromString(channelId);
    jint jNotificationId = mUserSettings.getNextNotificationId();
    QJniObject jTitle = QJniObject::fromString(author.getName());
    QJniObject jMsg = QJniObject::fromString(msg);
    jlong jWhen = when.toMSecsSinceEpoch();
    jint jIconType = (int)iconType;

    jbyteArray jAvatar = nullptr;
    const auto avatarUrl = author.getAvatarThumbHttpUrl();

    if (!avatarUrl.isEmpty() && mAvatars.count(avatarUrl))
    {
        const QByteArray& jpg = mAvatars[avatarUrl];
        jAvatar = env->NewByteArray(jpg.size());
        env->SetByteArrayRegion(jAvatar, 0, jpg.size(), (jbyte*)jpg.data());
    }
    else
    {
        jAvatar = env->NewByteArray(0);
    }

    auto [javaClass, methodId] = JniUtils::getClassAndMethod(
        env,
        "com/gmail/mfnboer/NewMessageNotifier",
        "createNotification",
        "(Ljava/lang/String;ILjava/lang/String;Ljava/lang/String;JI[B)V");

    if (!javaClass || !methodId)
        return;

    QJniObject::callStaticMethod<void>(
        javaClass,
        methodId,
        jChannelId.object<jstring>(),
        jNotificationId,
        jTitle.object<jstring>(),
        jMsg.object<jstring>(),
        jWhen,
        jIconType,
        jAvatar);
#else
    Q_UNUSED(channelId);
    Q_UNUSED(author);
    Q_UNUSED(msg);
    Q_UNUSED(when);
    Q_UNUSED(iconType);
#endif
}

void OffLineMessageChecker::saveSession(const ATProto::ComATProtoServer::Session& session)
{
    mUserSettings.saveSession(session);
    mUserSettings.sync();
}

void OffLineMessageChecker::resumeSession(const QString& did, bool retry)
{
    qDebug() << "Resume session, retry:" << retry << "did:" << did;
    const auto session = mUserSettings.getSavedSession(did);
    const bool useOAuth = mUserSettings.getOAuthEnabled(did);

    if (!session)
    {
        qWarning() << "No saved session";
        exit(EXIT_OK);
        return;
    }

    mUserDid = session->mDid;
    const auto pdsDpopNonce = mUserSettings.getPdsDpopNonce(did);

    // Need a longer network transfer timeout for an Android background process.
    auto xrpc = std::make_unique<Xrpc::Client>(mNetwork, "", pdsDpopNonce);
    xrpc->setUserAgent(AppDefinitions::getUserAgentString());
    xrpc->setOAuthNewTokensCb(mUserSettings.getTokenSetter(did));

    connect(xrpc.get(), &Xrpc::Client::pdsDpopNonceChanged, this,
        [this, did](const QString nonce){ mUserSettings.setPdsDpopNonce(did, std::move(nonce)); });
    connect(xrpc.get(), &Xrpc::Client::authDpopNonceChanged, this,
        [this, did](const QString nonce){ mUserSettings.setAuthDpopNonce(did, std::move(nonce)); });

    mBsky = std::make_shared<ATProto::Client>(std::move(xrpc), this);
    mBsky->setServiceAppView(mUserSettings.getServiceAppView(did));
    mBsky->setServiceChat(mUserSettings.getServiceChat(did));
    mBsky->setServiceHostVideo(mUserSettings.getServiceVideoHost(did));
    mBsky->setServiceDidVideo(mUserSettings.getServiceVideoDid(did));
    mBsky->setServiceModeration(mUserSettings.getServiceModeration(did));

    if (useOAuth)
    {
#if defined(Q_OS_ANDROID)
        const QString alias = mUserSettings.getOAuthDpopKeyAlias(did);
        mBsky->oauthSetDpopKeyAlias(alias);
#else
        qWarning() << "Offline message checker only implemented for Android";
        exit(EXIT_FAILED);
        return;
#endif
        const auto authDpopNonce = mUserSettings.getAuthDpopNonce(did);

        mBsky->oauthResumeSession(OAuthController::getClientId(), *session, {},
            [this] {
                qDebug() << "Session resumed";
                saveSession(*mBsky->getSession());

                // Session has been refreshed already
                getUserPreferences();
            },
            [this, did, session](const QString& error, const QString& msg, const QString& accessToken, const QString& refreshToken){
                qWarning() << "Session could not be resumed:" << error << " - " << msg;

                if (ATProto::ATProtoErrorMsg::isTokenFailure(error))
                {
                    mUserSettings.clearTokens(did);
                    exit(EXIT_FAILED);
                }
                else if (error == ATProto::ATProtoErrorMsg::PDS_NOT_FOUND)
                {
                    qWarning() << "PDS not found, network failure";
                    mUserSettings.saveTokens(did, accessToken, refreshToken);
                    exit(EXIT_NETWORK_FAILURE);
                }
                else
                {
                    mUserSettings.saveTokens(did, accessToken, refreshToken);
                    exit(EXIT_RETRY);
                }
            },
            authDpopNonce);
    }
    else
    {
        mBsky->resumeSession(*session,
            [this] {
                qDebug() << "Session resumed";
                saveSession(*mBsky->getSession());
                refreshSession();
            },
            [this, did, retry, session](const QString& error, const QString& msg){
                qWarning() << "Session could not be resumed:" << error << " - " << msg;

                if (!retry && ATProto::ATProtoErrorMsg::isTokenFailure(error))
                {
                    mBsky->setSession(std::make_shared<ATProto::ComATProtoServer::Session>(*session));
                    mBsky->refreshSession(
                        [this, did]{
                            qDebug() << "Session refreshed";
                            saveSession(*mBsky->getSession());
                            resumeSession(did, true);
                        },
                        [this, did, session](const QString& error, const QString& msg){
                            qDebug() << "Session could not be refreshed:" << error << " - " << msg;

                            if (ATProto::ATProtoErrorMsg::isTokenFailure(error))
                            {
                                mUserSettings.clearTokens(did);
                                exit(EXIT_FAILED);
                            }
                            else
                            {
                                mUserSettings.saveTokens(did, "", session->mRefreshJwt);
                            }

                            exit(EXIT_RETRY);
                        });
                }
                else if (ATProto::ATProtoErrorMsg::isTokenFailure(error))
                {
                    mUserSettings.saveTokens(did, "", session->mRefreshJwt);
                    exit(EXIT_RETRY);
                }
                else if (error == ATProto::ATProtoErrorMsg::PDS_NOT_FOUND)
                {
                    qWarning() << "PDS not found, network failure";
                    mUserSettings.saveTokens(did, session->mAccessJwt, session->mRefreshJwt);
                    exit(EXIT_NETWORK_FAILURE);
                }
                else
                {
                    mUserSettings.saveTokens(did, session->mAccessJwt, session->mRefreshJwt);
                    exit(EXIT_RETRY);
                }
            });
    }
}

void OffLineMessageChecker::refreshSession()
{
    Q_ASSERT(mBsky);
    qDebug() << "Refresh session";

    const auto* session = mBsky->getSession();
    if (!session)
    {
        qWarning() << "No session to refresh.";
        exit(EXIT_OK);
        return;
    }

    mBsky->refreshSession(
        [this]{
            qDebug() << "Session refreshed";
            saveSession(*mBsky->getSession());
            getUserPreferences();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "Session could not be refreshed:" << error << " - " << msg;

            if (ATProto::ATProtoErrorMsg::isTokenFailure(error))
            {
                mUserSettings.clearTokens(mBsky->getSessionDid());
                exit(EXIT_FAILED);
            }

            exit(EXIT_RETRY);
        });
}

void OffLineMessageChecker::getUserPreferences()
{
    qDebug() << "Get user preferences";

    mBsky->getPreferences(
        [this](auto prefs){
            mUserPreferences = prefs;
            mMutedWords.load(mUserPreferences);
            getNotificationPreferences();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            exit(EXIT_RETRY);
        });
}

void OffLineMessageChecker::getNotificationPreferences()
{
    qDebug() << "Get notification preferences";

    mBsky->getNotificationPreferences(
        [this](auto prefs){
            mNotificationPrefs = prefs->mPreferences;
            getChatNotificationPreferences();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            exit(EXIT_RETRY);
        });
}

void OffLineMessageChecker::getChatNotificationPreferences()
{
    qDebug() << "Get chat notification preferences";

    mBsky->getChatNotificationPreferences(
        [this](auto prefs){
            mChatNotificationPrefs = prefs->mPreferences;
            checkUnreadNotificationCount();
        },
        [this](const QString& error, const QString& msg){
            qWarning() << error << " - " << msg;
            exit(EXIT_RETRY);
        });
}

void OffLineMessageChecker::checkUnreadNotificationCount()
{
    const int prevUnread = mUserSettings.getOfflineUnread(mUserDid);
    qDebug() << "Check unread notification count, last unread:" << prevUnread;

    mBsky->getUnreadNotificationCount({},
        [this, prevUnread](int unread){
            qDebug() << "Unread notification count:" << unread;
            int newCount = unread - prevUnread;

            if (newCount < 0)
            {
                qDebug() << "Unread notification count has been reset by another client";
                newCount = unread;
                mUserSettings.setOfflineUnread(mUserDid, 0);
                mUserSettings.sync();
            }

            if (newCount == 0)
            {
                qDebug() << "No new posts";
                checkUnreadChatNotificationCount();
                return;
            }

            getNotifications(newCount);
        },
        [this](const QString& error, const QString& msg){
            qWarning() << "Failed to get unread notification count:" << error << " - " << msg;
            checkUnreadChatNotificationCount();
        });
}

void OffLineMessageChecker::getNotifications(int toRead)
{
    qDebug() << "Get notifications:" << toRead;
    const int limit = std::min(toRead, 100); // 100 is max that can be retreived in 1 request

    mBsky->listNotifications(limit, {}, {}, {},
        [this, toRead](auto notifications){
            filterNotifications(notifications);
            const bool added = mNotificationListModel.addNotifications(std::move(notifications), mBsky, false,
                [this]{ checkUnreadChatNotificationCount(); });

            const int prevUnread = mUserSettings.getOfflineUnread(mUserDid);
            mUserSettings.setOfflineUnread(mUserDid, prevUnread + toRead);
            mUserSettings.sync();

            if (!added)
                checkUnreadChatNotificationCount();
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "getNotifications FAILED:" << error << " - " << msg;
            checkUnreadChatNotificationCount();
        },
        false);
}

void OffLineMessageChecker::filterNotifications(ATProto::AppBskyNotification::ListNotificationsOutput::SharedPtr notifications) const
{
    if (!notifications)
        return;

    for (auto it = notifications->mNotifications.begin(); it != notifications->mNotifications.end(); )
    {
        const auto& notification = *it;

        switch (notification->mReason)
        {
        case ATProto::AppBskyNotification::NotificationReason::LIKE:
            if (mNotificationPrefs->mLike && mNotificationPrefs->mLike->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::REPOST:
            if (mNotificationPrefs->mRepost && mNotificationPrefs->mRepost->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::FOLLOW:
            if (mNotificationPrefs->mFollow && mNotificationPrefs->mFollow->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::MENTION:
            if (mNotificationPrefs->mMention && mNotificationPrefs->mMention->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::REPLY:
            if (mNotificationPrefs->mReply && mNotificationPrefs->mReply->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::QUOTE:
            if (mNotificationPrefs->mQuote && mNotificationPrefs->mQuote->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::STARTERPACK_JOINED:
            if (mNotificationPrefs->mStarterpackJoined && mNotificationPrefs->mStarterpackJoined->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::VERIFIED:
            if (mNotificationPrefs->mVerified && mNotificationPrefs->mVerified->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::UNVERIFIED:
            if (mNotificationPrefs->mUnverified && mNotificationPrefs->mUnverified->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::LIKE_VIA_REPOST:
            if (mNotificationPrefs->mLikeViaRepost && mNotificationPrefs->mLikeViaRepost->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::REPOST_VIA_REPOST:
            if (mNotificationPrefs->mRepostViaRepost && mNotificationPrefs->mRepostViaRepost->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::SUBSCRIBED_POST:
            if (mNotificationPrefs->mSubscribedPost && mNotificationPrefs->mSubscribedPost->mPush)
            {
                ++it;
                continue;
            }

            break;
        case ATProto::AppBskyNotification::NotificationReason::UNKNOWN:
            break;
        }

        qDebug() << "Remove push notification:" << notification->mRawReason;
        it = notifications->mNotifications.erase(it);
    }
}

void OffLineMessageChecker::checkUnreadChatNotificationCount()
{
    if (!mUserSettings.mustCheckOfflineChat(mUserDid))
    {
        qDebug() << "Chat messages must not be checked";
        getAvatars();
        return;
    }

    const bool chatPush = mChatNotificationPrefs && mChatNotificationPrefs->mChat && mChatNotificationPrefs->mChat->mPush;
    const bool chatRequestPush = mChatNotificationPrefs && mChatNotificationPrefs->mChatRequest && mChatNotificationPrefs->mChatRequest->mPush;

    if (!chatPush && !chatRequestPush)
    {
        qDebug() << "Chat push notifications are off";
        getAvatars();
        return;
    }

    qDebug() << "Check unread chat counts";

    mBsky->getConvoUnreadCounts(true,
        [this](ATProto::ChatBskyConvo::ConvoUnreadCountsOutput::SharedPtr output){
            // We cannot test against the previous unread counts as these counts are
            // unread convos and not unread messages.
            if (output->mUnreadAcceptedConvos <= 0 && output->mUnreadRequestConvos <= 0)
            {
                qDebug() << "No unread convos";
                getAvatars();
                return;
            }

            getChatNotifications();
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "checkUnreadChatNotificationCount FAILED:" << error << " - " << msg;
            getAvatars();
        }
    );
}

void OffLineMessageChecker::getChatNotifications()
{
    qDebug() << "Get chat notifications";

    // We used to list only unread convos, but that will not get convos with
    // new reactions or unread join requests.
    mBsky->listConvos({}, false, {}, {}, {}, {},
        [this](ATProto::ChatBskyConvo::ConvoListOutput::SharedPtr output){
            const bool chatPush = mChatNotificationPrefs && mChatNotificationPrefs->mChat && mChatNotificationPrefs->mChat->mPush;

            if (chatPush)
            {
                const QString lastRev = mUserSettings.getOfflineChatCheckRev(mUserDid);
                const QString rev = mNotificationListModel.addNotifications(output, lastRev, mUserDid);

                if (!rev.isNull() && rev > lastRev)
                    mUserSettings.setOfflineChatCheckRev(mUserDid, rev);
            }

            const bool chatRequestPush = mChatNotificationPrefs && mChatNotificationPrefs->mChatRequest && mChatNotificationPrefs->mChatRequest->mPush;

            if (chatRequestPush)
            {
                getChatRequestNotifications(output);
                return;
            }

            getAvatars();
        },
        [this](const QString& error, const QString& msg){
            qDebug() << "getChatNotifications FAILED:" << error << " - " << msg;
            getAvatars();
        }
    );
}

void OffLineMessageChecker::getChatRequestNotifications(ATProto::ChatBskyConvo::ConvoListOutput::SharedPtr convoList)
{
    qDebug() << "Get chat request notifications";
    ATProto::ChatBskyConvo::ConvoView::List unreadConvos;

    for (const auto& convo : convoList->mConvos)
    {
        if (!convo->mKind || !ATProto::holdsNonNull<ATProto::ChatBskyConvo::GroupConvo::SharedPtr>(*convo->mKind))
            continue;

        const auto& group = std::get<ATProto::ChatBskyConvo::GroupConvo::SharedPtr>(*convo->mKind);

        if (group->mUnreadJoinRequestCount.value_or(0) > 0)
        {
            qDebug() << "Unread join requests:" << *group->mUnreadJoinRequestCount << "convo:" << convo->mId << group->mName;
            unreadConvos.push_back(convo);
        }
    }

    continueChatRequestNotifications(unreadConvos);
}

void OffLineMessageChecker::continueChatRequestNotifications(const ATProto::ChatBskyConvo::ConvoView::List& convos, int index)
{
    qDebug() << "Convos to check:" << convos.size() << "index:" << index;

    if (index >= (int)convos.size())
    {
        mUserSettings.setOfflineJoinRequestCheck(mUserDid, QDateTime::currentDateTime());
        getAvatars();
        return;
    }

    const auto& convo = convos[index];
    qDebug() << "Check convo:" << convo->mId;

    mBsky->listJoinRequests(convo->mId, {}, {},
        [this, convos, index](ATProto::ChatBskyGroup::JoinRequestsOutput::SharedPtr output){
            const QDateTime lastCheck = mUserSettings.getOfflineJoinRequestCheck(mUserDid);

            // Newest reqeusts are at the end
            for (const auto& request : output->mRequests | std::ranges::views::reverse)
            {
                if (request->mRequestedAt < lastCheck)
                    break;

                mNotificationListModel.addJoinRequest(*convos[index], *request, mUserDid);
            }

            continueChatRequestNotifications(convos, index + 1);
        },
        [this, convos, index](const QString& error, const QString& msg){
            qDebug() << "getChatNotifications FAILED:" << error << " - " << msg;
            continueChatRequestNotifications(convos, index + 1);
        }
    );
}

void OffLineMessageChecker::getAvatars()
{
    std::set<QString> avatarUrls;
    const auto& notifications = mNotificationListModel.getNotifications();

    if (notifications.empty())
    {
        qDebug() << "No notifications";
        exit(EXIT_OK);
    }

    for (const auto& notification : notifications)
    {
        const QString url = notification.getAuthor().getAvatarThumbHttpUrl();

        if (!url.isEmpty())
            avatarUrls.insert(url);
    }

    const QStringList urls(avatarUrls.begin(), avatarUrls.end());
    getAvatars(urls);
}

void OffLineMessageChecker::getAvatars(const QStringList& urls)
{
    if (urls.isEmpty())
    {
        createNotifications();
        return;
    }

    const QString url = urls.front();
    const auto remainingUrls = urls.mid(1);
    qDebug() << "Get avatar:" << url;

    const bool validUrl = mImageReader.getImage(url,
        [this, url, remainingUrls](QImage image){
            QByteArray blob;
            PhotoPicker::createBlob(blob, 250'000, image, { "png" });

            if (!blob.isNull())
                mAvatars[url] = blob;
            else
                qWarning() << "Could not convert avatar to blob:" << url;

            getAvatars(remainingUrls);
        },
        [this, remainingUrls](const QString& error){
            qWarning() << "Failed to get avatar:" << error;
            getAvatars(remainingUrls);
        });

    if (!validUrl)
        getAvatars(remainingUrls);
}

void OffLineMessageChecker::createNotifications()
{
    const auto& notifications = mNotificationListModel.getNotifications();
    qDebug() << "Create notifications:" << notifications.size();

    for (const auto& notification : notifications)
        createNotification(notification);

    exit(EXIT_OK);
}

void OffLineMessageChecker::createNotification(const Notification& notification)
{
    const PostCache& reasonPostCache = mNotificationListModel.getReasonPostCache();
    const PostRecord postRecord = notification.getPostRecord();

    QString msg = !postRecord.isNull() ? getNotificationText(postRecord) : "";
    QString channelId = CHANNEL_POST;
    IconType iconType = IconType::POST;

    switch (notification.getReason())
    {
    case Notification::Reason::NOTIFICATION_REASON_LIKE:
    case Notification::Reason::NOTIFICATION_REASON_LIKE_VIA_REPOST:
    {
        channelId = CHANNEL_LIKE;
        iconType = IconType::LIKE;
        msg = notification.getReason() == Notification::Reason::NOTIFICATION_REASON_LIKE ?
                QObject::tr("<b>Liked your post</b>") :
                QObject::tr("<b>Liked your repost</b>");
        const Post post = notification.getReasonPost(reasonPostCache);
        const auto reasonPostText = getNotificationText(post);

        if (!reasonPostText.isEmpty())
            msg.append("<br>" + reasonPostText);

        break;
    }
    case Notification::Reason::NOTIFICATION_REASON_REPOST:
    case Notification::Reason::NOTIFICATION_REASON_REPOST_VIA_REPOST:
    {
        channelId = CHANNEL_REPOST;
        iconType = IconType::REPOST;
        msg = notification.getReason() == Notification::Reason::NOTIFICATION_REASON_REPOST ?
                QObject::tr("<b>Reposted your post</b>") :
                QObject::tr("<b>Reposted your repost</b>");
        const Post post = notification.getReasonPost(reasonPostCache);
        const auto reasonPostText = getNotificationText(post);

        if (!reasonPostText.isEmpty())
            msg.append("<br>" + reasonPostText);

        break;
    }
    case Notification::Reason::NOTIFICATION_REASON_FOLLOW:
        channelId = CHANNEL_FOLLOW;
        iconType = IconType::FOLLOW;
        msg = QObject::tr("<b>Follows you</b>");
        break;
    case Notification::Reason::NOTIFICATION_REASON_MENTION:
        iconType = IconType::MENTION;
        msg = QObject::tr("<b>Mentioned you</b><br>") + msg;
        break;
    case Notification::Reason::NOTIFICATION_REASON_REPLY:
        msg = QObject::tr("<b>Replied to your post</b><br>") + msg;
        break;
    case Notification::Reason::NOTIFICATION_REASON_QUOTE:
        msg = QObject::tr("<b>Quoted your post</b><br>") + msg;
        break;
    case Notification::Reason::NOTIFICATION_REASON_SUBSCRIBED_POST:
        msg = QObject::tr("<b>Subscribed post</b><br>") + msg;
        channelId = CHANNEL_ACTIVITY_SUBSCRIPTION;
        break;
    case Notification::Reason::NOTIFICATION_REASON_DIRECT_MESSAGE:
    {
        channelId = CHANNEL_CHAT;
        iconType = IconType::CHAT;
        const QString title = notification.getChatGroupTitle().isEmpty() ? "Direct message" : notification.getChatGroupTitle();
        msg = QObject::tr("<b>%1</b><br>").arg(title) + notification.getDirectMessage().getFormattedText();
        break;
    }
    case Notification::Reason::NOTIFICATION_REASON_DIRECT_MESSAGE_REACTION:
    {
        channelId = CHANNEL_CHAT;
        iconType = IconType::CHAT;
        const QString title = notification.getChatGroupTitle().isEmpty() ? "Direct message" : notification.getChatGroupTitle();
        const auto& msgAndReaction = notification.getDirectMessageAndReaction();
        msg = QObject::tr("<b>%1</b><br>Reaction %2 to: %3").arg(
                title,
                msgAndReaction.getReactionView().getEmoji(),
                msgAndReaction.getMessageView().getFormattedText());
        break;
    }
    case Notification::Reason::NOTIFICATION_REASON_CHAT_JOIN_REQUEST:
        channelId = CHANNEL_CHAT;
        iconType = IconType::CHAT_REQUEST;
        msg = QObject::tr("<b>Join request</b><br>") + notification.getJoinRequest().getTitle();
        break;
    case Notification::Reason::NOTIFICATION_REASON_VERIFIED:
        channelId = CHANNEL_VERIFICATION;
        iconType = IconType::VERIFICATION;
        msg = QObject::tr("<b>Verified you</b>");
        break;
    case Notification::Reason::NOTIFICATION_REASON_UNVERIFIED:
        channelId = CHANNEL_VERIFICATION;
        iconType = IconType::VERIFICATION;
        msg = QObject::tr("<b>Deleted your verification</b>");
        break;
    case Notification::Reason::NOTIFICATION_REASON_STARTERPACK_JOINED:
    case Notification::Reason::NOTIFICATION_REASON_INVITE_CODE_USED:
    case Notification::Reason::NOTIFICATION_REASON_NEW_LABELS:
    case Notification::Reason::NOTIFICATION_REASON_UNKNOWN:
        return;
    }

    QDateTime when = notification.getTimestamp();

    if (when.isNull())
        when = QDateTime::currentDateTimeUtc();

    createNotification(channelId, notification.getAuthor(), msg, when, iconType);
}

template<class Entity>
QString getEntityAttachmentNotificationText(const Entity& entity)
{
    const auto images = entity.getImages();

    for (const auto& image : images)
    {
        const auto altText = image.getAlt();

        if (!altText.isEmpty())
            return ATProto::RichTextMaster::plainToHtml(altText);
    }

    const auto video = entity.getVideoView();

    if (video)
    {
        const auto altText = video->getAlt();

        if (!altText.isEmpty())
            return ATProto::RichTextMaster::plainToHtml(altText);
    }

    const auto external = entity.getExternalView();

    if (external)
    {
        const auto title = external->getTitle();

        if (!title.isEmpty())
            return ATProto::RichTextMaster::plainToHtml(title);

        const auto description = external->getDescription();

        if (!description.isEmpty())
            return ATProto::RichTextMaster::plainToHtml(description);
    }

    return {};
}

template<class Entity>
QString getEntityNotificationText(const Entity& entity)
{
    const auto text = entity.getFormattedText();

    if (!text.isEmpty())
        return text;

    return getEntityAttachmentNotificationText(entity);
}

QString OffLineMessageChecker::getNotificationText(const Post& post) const
{
    const auto postText = getEntityNotificationText(post);

    if (!postText.isEmpty())
        return postText;

    const auto record = post.getRecordView();

    if (record)
    {
        const auto recordText = getEntityNotificationText(*record);

        if (!recordText.isEmpty())
            return recordText;
    }

    const auto recordWithMedia = post.getRecordWithMediaView();

    if (recordWithMedia)
    {
        const auto recordText = getEntityAttachmentNotificationText(*recordWithMedia);

        if (!recordText.isEmpty())
            return recordText;

        const auto record = recordWithMedia->getRecord();

        if (!record.isNull())
        {
            const auto recordText = getEntityNotificationText(record);

            if (!recordText.isEmpty())
                return recordText;
        }
    }

    return {};
}

QString OffLineMessageChecker::getNotificationText(const PostRecord& postRecord) const
{
    const QString text = postRecord.getFormattedText();

    if (!text.isEmpty())
        return text;

    const auto& images = postRecord.getImages();

    if (images)
    {
        for (const auto& image : images->mImages)
        {
            if (!image->mAlt.isEmpty())
                return image->mAlt;
        }
    }

    const auto& video = postRecord.getVideo();

    if (video)
    {
        if (!video->mAlt.value_or("").isEmpty())
            return *video->mAlt;
    }

    const auto& external = postRecord.getExternal();

    if (external && external->mExternal)
    {
        if (!external->mExternal->mTitle.isEmpty())
            return external->mExternal->mTitle;

        if (!external->mExternal->mDescription.isEmpty())
            return external->mExternal->mDescription;
    }

    return "";
}

void OffLineMessageChecker::checkNotificationPermission()
{
#if defined(Q_OS_ANDROID)
    static const QString POST_NOTIFICATIONS = "android.permission.POST_NOTIFICATIONS";

    const auto osVersion = QOperatingSystemVersion::current();

    if (osVersion < QOperatingSystemVersion::Android13)
    {
        qDebug() << "Android version:" << osVersion;
        sNotificationPermissionGranted = true;
    }

    if (!AndroidUtils::checkPermission(POST_NOTIFICATIONS))
    {
        qDebug() << "No permission:" << POST_NOTIFICATIONS;
        sNotificationPermissionGranted = false;
    }

    sNotificationPermissionGranted = true;
#else
    sNotificationPermissionGranted = false;
#endif
}

void OffLineMessageChecker::start(bool wifiOnly)
{
    stopWaiting();

#if defined(Q_OS_ANDROID)
    // Do not peroform the permission check here. It seems that sometimes
    // crashes when the app is going into pause mode.
    if (!sNotificationPermissionGranted)
    {
        qDebug() << "No permission to send notifications";
        return;
    }

    qDebug() << "Start offline message checker";
    jboolean jWifiOnly = wifiOnly;

    QJniObject::callStaticMethod<void>(
        "com/gmail/mfnboer/NewMessageChecker",
        "startChecker",
        "(Z)V",
        jWifiOnly);
#else
    Q_UNUSED(wifiOnly);
#endif
}

void OffLineMessageChecker::forceStop()
{
#if defined(Q_OS_ANDROID)
    qDebug() << "Force stop offline message checker";

    QJniObject::callStaticMethod<void>(
        "com/gmail/mfnboer/NewMessageChecker",
        "stopChecker",
        "()V");
#endif
}

void OffLineMessageChecker::waitForStop(const StoppedCb& stoppedCb)
{
    qDebug() << "Check if message checker stopped";

    if (!stoppedCb)
    {
        qWarning() << "No callback set";
        return;
    }

    if (!sUserSettings)
    {
        qWarning() << "User settings not initialized";
        stoppedCb();
        return;
    }

    // Reload settings
    sUserSettings->sync();

    if (!sUserSettings->isOfflineMessageCheckRunning())
    {
        qDebug() << "Message checker is not running";
        stoppedCb();
        return;
    }

    const auto lastCheck = sUserSettings->getOfflineMessageCheckTimestamp();

    if (!lastCheck.isValid())
    {
        qWarning() << "Last check time is not set";
        sUserSettings->setOfflineMessageCheckRunning(false);
        stoppedCb();
        return;
    }

    qDebug() << "Message checker is running since:" << lastCheck;

    const auto now = QDateTime::currentDateTime();
    const auto period = now - lastCheck;

    if (period > 10s)
    {
        qWarning() << "Last message check:" << lastCheck << "assume check was killed";
        sUserSettings->setOfflineMessageCheckRunning(false);
        stoppedCb();
        return;
    }

    sStoppedCb = stoppedCb;
    sWaitForStopTimer.start(500ms);
}

void OffLineMessageChecker::stopWaiting()
{
    qDebug() << "Stop waiting";
    sStoppedCb = {};
    sWaitForStopTimer.stop();
}

void OffLineMessageChecker::init(UserSettings* userSettings)
{
    qDebug() << "Init";
    sUserSettings = userSettings;
    sWaitForStopTimer.setSingleShot(true);
    sWaitForStopTimer.callOnTimeout([]{ waitForStop(sStoppedCb); });
    createNotificationChannels();
}

void OffLineMessageChecker::createNotificationChannels()
{
#if defined(Q_OS_ANDROID)
    QJniEnvironment env;

    for (const auto& channel : NOTIFCATION_CHANNELS)
    {
        QJniObject jId = QJniObject::fromString(channel.mId);
        QJniObject jName = QJniObject::fromString(channel.mName);
        QJniObject jDescription = QJniObject::fromString(channel.mDescription);

        QJniObject::callStaticMethod<void>(
            "com/gmail/mfnboer/NewMessageNotifier",
            "createNotificationChannel",
            "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
            jId.object<jstring>(),
            jName.object<jstring>(),
            jDescription.object<jstring>());
    }
#endif
}

}
