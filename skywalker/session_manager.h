// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#pragma once
#include "non_active_user.h"
#include "user_settings.h"
#include <unordered_map>

namespace Skywalker {

class Skywalker;

class SessionManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int activeUserUnreadNotificationCount READ getActiveUserUnreadNotificationCount NOTIFY activeUserUnreadNotificationCountChanged FINAL)
    Q_PROPERTY(NonActiveUser::List nonActiveUsers READ getNonActiveUsers NOTIFY nonActiveUsersChanged FINAL)
    Q_PROPERTY(NonActiveUser::List nonActiveNotifications READ getNonActiveNotifications NOTIFY nonActiveNotificationsChanged FINAL)
    QML_ELEMENT

public:
    using SuccessCb = std::function<void()>;
    using ErrorCb = std::function<void(const QString& error, const QString& message)>;

    SessionManager(QObject* parent = nullptr);
    explicit SessionManager(Skywalker* skywalker, QObject* parent = nullptr);

    void clear();

    void insertSession(const QString& did, ATProto::Client* client);
    Q_INVOKABLE void deleteSession(const QString& did);
    void resumeAndRefreshNonActiveUsers();
    bool resumeAndRefreshSession(const QString& did);
    void resumeAndRefreshSession(ATProto::Client* client, const ATProto::ComATProtoServer::Session& session,
                                 int refreshDelayCount = 0, const SuccessCb& successCb = nullptr,
                                 const ErrorCb& errorCb = nullptr);

    void startRefreshTimers();
    void stopRefreshTimers();

    void saveTokens();

    void setUnreadExtraCount(const QString& did, int unread);
    void setUnreadNotificationCount(const QString& did, int unread);
    int getUnreadNotificationCount(const QString& did) const;
    int getTotalUnreadNotificationCount() const;
    int getActiveUserUnreadNotificationCount() const;

    Q_INVOKABLE QString guessHostingProvider(const QString& did) const;
    Q_INVOKABLE bool hasSession(const QString& did) const { return mDidSessionMap.contains(did); }
    Q_INVOKABLE bool hasNonActiveUsers() const { return !mNonActiveUsers.empty(); }
    const NonActiveUser::List& getNonActiveUsers() const { return mNonActiveUsers; }
    const NonActiveUser::List& getNonActiveNotifications() const;
    Q_INVOKABLE NonActiveUser* getNonActiveUserUnexpired(const QString& did) const;

    ATProto::Client* getActiveUserBskyClient() const;
    ATProto::Client::SharedPtr getBskyClientFor(const QString& did) const;
    ATProto::Client* getBskyClientRaw(const QString& did) const;
    Skywalker* getSkywalker();

    Q_INVOKABLE void startCacheTimeout();
    Q_INVOKABLE void stopCacheTimeout();

    void pause();
    void resume();

signals:
    void activeSessionExpired(const QString& msg);
    void totalUnreadNotificationCountChanged(int count);
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    void newNotificationsReceived(const QString& did, int count);
#endif
    void activeUserUnreadNotificationCountChanged();
    void nonActiveUsersChanged();
    void nonActiveNotificationsChanged();

private:
    struct Session
    {
        using Ptr = std::unique_ptr<Session>;

        ATProto::Client* mBsky = nullptr;

        // The session may get deleted when refreshing fails. Other components,
        // e.g. PostUtils in the composer may still have a reference to the client.
        // By making this a shared reference, there will be no null ptrs. An expired
        // client will simply fail any requests that are made. That is fine.
        ATProto::Client::SharedPtr mSharedBsky;

        int mUnreadNotificationCount = 0;
        int mUnreadExtraCount = 0;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        bool mHasUnreadCount = false;
#endif
        QTimer mRefreshNotificationInitialDelayTimer;
        QTimer mRefreshNotificationTimer;
        NonActiveUser::Ptr mNonActiveUser;
    };

    Session::Ptr createSession(const QString& did, ATProto::Client::SharedPtr rawBsky, ATProto::Client* bsky);
    void insertSession(const QString& did, Session::Ptr session);
    void addNonActiveUser(NonActiveUser* nonActiveUser);
    void addExpiredUser(const QString& did);
    Session* getSession(const QString& did) const;
    void startRefreshTimers(const QString& did, int initialDelayCount);
    void stopRefreshTimers(const QString& did);
    void startNotificationRefreshTimers(const QString& did, int initialDelayCount);
    void stopNotificationRefreshTimers(const QString& did);
    void enableNotificationsNonActiveUsers();
    void disableNotificationsNonActiveUsers();
    void refreshNotificationCount(const QString& did);
    void updateTokens();
    void clearCache();

    void resumeAndRefreshSessionSuccess(
        const QString& did, int refreshDelayCount,
        const SuccessCb& successCb, const ErrorCb& errorCb);

    std::unordered_map<QString, Session::Ptr> mDidSessionMap;
    Skywalker* mSkywalker = nullptr;
    UserSettings* mUserSettings = nullptr;
    NonActiveUser::List mNonActiveUsers;

    // Container to keep alive expired non-active users
    std::vector<NonActiveUser::Ptr> mExpiredUsers;
    QTimer mCacheTimer;
};

}
