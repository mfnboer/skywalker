// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "draft_posts.h"
#include "enums.h"
#include "password_encryption.h"
#include "profile.h"
#include "search_feed.h"
#include "uri_with_expiry.h"
#include <QEventLoop>
#include <QObject>
#include <QSettings>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace Skywalker {

class IUserSettingsAnniversary
{
public:
    virtual ~IUserSettingsAnniversary() = default;
    virtual QDate getAnniversaryNoticeDate(const QString& did) const = 0;
    virtual void setAnniversaryNoticeDate(const QString& did, QDate date) = 0;
};

class IUserSettingsContentFilter
{
public:
    virtual ~IUserSettingsContentFilter() = default;

    // listUri can be "following" for label prefs for your following list
    virtual void setContentLabelPref(
        const QString& did, const QString& listUri, const QString& labelerDid,
        const QString& labelId, QEnums::ContentPrefVisibility pref) = 0;

    virtual QEnums::ContentPrefVisibility getContentLabelPref(
        const QString& did, const QString& listUri,
        const QString& labelerDid, const QString& labelId) const = 0;

    virtual void removeContentLabelPref(const QString& did, const QString& listUri, const QString& labelerDid,
                                const QString& labelId) = 0;

    virtual void removeContentLabelPrefList(const QString& did, QString listUri) = 0;

    // tuple: listUri, labelerDid, labelId
    virtual std::vector<std::tuple<QString, QString, QString>> getContentLabelPrefKeys(const QString& did) const = 0;

    virtual QStringList getContentLabelPrefListUris(const QString& did) const = 0;

    virtual QStringList getLabels(const QString& did, const QString& labelerDid) const = 0;
    virtual void setLabels(const QString& did, const QString& labelerDid, const QStringList labels) = 0;
    virtual void removeLabels(const QString& did, const QString& labelerDid) = 0;
    virtual bool containsLabeler(const QString& did, const QString& labelerDid) const = 0;

    virtual bool getFixedLabelerEnabled(const QString& did, const QString& labelerDid) const = 0;
    virtual void setFixedLabelerEnabled(const QString& did, const QString& labelerDid, bool enabled) = 0;
};

class UserSettings : public QObject,
                     public IUserSettingsAnniversary,
                     public IUserSettingsContentFilter
{
    Q_OBJECT
    Q_PROPERTY(QString backgroundColor READ getBackgroundColor WRITE setBackgroundColor NOTIFY backgroundColorChanged FINAL)
    Q_PROPERTY(QString textColor READ getTextColor WRITE setTextColor NOTIFY textColorChanged FINAL)
    Q_PROPERTY(QString accentColor READ getAccentColor WRITE setAccentColor NOTIFY accentColorChanged FINAL)
    Q_PROPERTY(QString linkColor READ getLinkColor WRITE setLinkColor NOTIFY linkColorChanged FINAL)
    Q_PROPERTY(QEnums::ThreadStyle threadStyle READ getThreadStyle WRITE setThreadStyle NOTIFY threadStyleChanged FINAL)
    Q_PROPERTY(QString threadColor READ getThreadColor WRITE setThreadColor NOTIFY threadColorChanged FINAL)
    Q_PROPERTY(QString threadPrefix READ getThreadPrefix WRITE setThreadPrefix NOTIFY threadPrefixChanged FINAL)
    Q_PROPERTY(double fontScale READ getFontScale WRITE setFontScale NOTIFY fontScaleChanged FINAL)
    Q_PROPERTY(QEnums::FavoritesBarPosition favoritesBarPosition READ getFavoritesBarPosition WRITE setFavoritesBarPosition NOTIFY favoritesBarPositionChanged FINAL)
    Q_PROPERTY(QEnums::ImagePreview imagePreview READ getImagePreview WRITE setImagePreview NOTIFY imagePreviewChanged FINAL)
    Q_PROPERTY(bool contentFilterStatsEnabled READ getContentFilterStatsEnabled WRITE setContentFilterStatsEnabled NOTIFY contentFilterStatsEnabledChanged FINAL)
    Q_PROPERTY(bool giantEmojis READ getGiantEmojis WRITE setGiantEmojis NOTIFY giantEmojisChanged FINAL)
    Q_PROPERTY(bool songlinkEnabled READ getSonglinkEnabled WRITE setSonglinkEnabled NOTIFY songlinkEnabledChanged FINAL)
    Q_PROPERTY(bool inAppBrowserEnabled READ getInAppBrowserEnabled WRITE setInAppBrowserEnabled NOTIFY inAppBrowserEnabledChanged FINAL)
    Q_PROPERTY(bool wrapLabels READ getWrapLabels WRITE setWrapLabels NOTIFY wrapLabelsChanged FINAL)
    Q_PROPERTY(bool showFollowsStatus READ getShowFollowsStatus WRITE setShowFollowsStatus NOTIFY showFollowsStatusChanged FINAL)
    Q_PROPERTY(bool showFollowsActiveStatus READ getShowFollowsActiveStatus WRITE setShowFollowsActiveStatus NOTIFY showFollowsActiveStatusChanged FINAL)
    Q_PROPERTY(bool showFeedbackButtons READ getShowFeedbackButtons WRITE setShowFeedbackButtons NOTIFY showFeedbackButtonsChanged FINAL)
    Q_PROPERTY(int sideBarDefaultWidth MEMBER SIDE_BAR_DEFAULT_WIDTH CONSTANT)
    Q_PROPERTY(bool sideBarLocked READ getSideBarLocked WRITE setSideBarLocked NOTIFY sideBarLockedChanged FINAL)
    Q_PROPERTY(QEnums::SideBarType sideBarType READ getSideBarType WRITE setSideBarType NOTIFY sideBarTypeChanged FINAL)
    Q_PROPERTY(QEnums::SideBarPosition sideBarPosition READ getSideBarPosition WRITE setSideBarPosition NOTIFY sideBarPositionChanged FINAL)
    Q_PROPERTY(bool gifAutoPlay READ getGifAutoPlay WRITE setGifAutoPlay NOTIFY gifAutoPlayChanged FINAL)
    Q_PROPERTY(bool videoSound READ getVideoSound WRITE setVideoSound NOTIFY videoSoundChanged FINAL)
    Q_PROPERTY(bool videoAutoPlay READ getVideoAutoPlay WRITE setVideoAutoPlay NOTIFY videoAutoPlayChanged FINAL)
    Q_PROPERTY(bool videoAutoLoad READ getVideoAutoLoad WRITE setVideoAutoLoad NOTIFY videoAutoLoadChanged FINAL)
    Q_PROPERTY(bool videoLoopPlay READ getVideoLoopPlay WRITE setVideoLoopPlay NOTIFY videoLoopPlayChanged FINAL)
    Q_PROPERTY(bool videoStreamingEnabled READ getVideoStreamingEnabled WRITE setVideoStreamingEnabled NOTIFY videoStreamingEnabledChanged FINAL)
    Q_PROPERTY(QEnums::VideoQuality videoQuality READ getVideoQuality WRITE setVideoQuality NOTIFY videoQualityChanged FINAL)
    Q_PROPERTY(QEnums::Script scriptRecognition READ getScriptRecognition WRITE setScriptRecognition NOTIFY scriptRecognitionChanged FINAL)
    Q_PROPERTY(bool showTrendingTopics READ getShowTrendingTopics WRITE setShowTrendingTopics NOTIFY showTrendingTopicsChanged FINAL)
    Q_PROPERTY(bool showSuggestedFeeds READ getShowSuggestedFeeds WRITE setShowSuggestedFeeds NOTIFY showSuggestedFeedsChanged FINAL)
    Q_PROPERTY(bool showSuggestedUsers READ getShowSuggestedUsers WRITE setShowSuggestedUsers NOTIFY showSuggestedUsersChanged FINAL)
    Q_PROPERTY(bool showSuggestedStarterPacks READ getShowSuggestedStarterPacks WRITE setShowSuggestedStarterPacks NOTIFY showSuggestedStarterPacksChanged FINAL)
    Q_PROPERTY(UriWithExpirySet* blocksWithExpiry READ getBlocksWithExpiry NOTIFY blocksWithExpiryChanged FINAL)
    Q_PROPERTY(UriWithExpirySet* mutesWithExpiry READ getMutesWithExpiry NOTIFY mutesWithExpiryChanged FINAL)
    Q_PROPERTY(QEnums::FeedOrder globalFeedOrder READ getGlobalFeedOrder WRITE setGlobalFeedOrder NOTIFY globalFeedOrderChanged FINAL)
    Q_PROPERTY(bool showTranslateLink READ getShowTranslateLink WRITE setShowTranslateLink NOTIFY showTranslateLinkChanged FINAL)
    QML_ELEMENT

public:
    static constexpr int SIDE_BAR_DEFAULT_WIDTH = 200;

    void reset();
    QJsonObject toJson() const;
    void fromJson(const QJsonObject& json);
    Q_INVOKABLE QString save(const QUrl& fileUri) const;
    Q_INVOKABLE QString load(const QUrl& fileUri);

    Q_INVOKABLE  static int getActiveOnlineIntervalMins();

    Q_INVOKABLE static QEnums::DisplayMode getActiveDisplayMode() { return sActiveDisplayMode; }
    Q_INVOKABLE void setActiveDisplayMode(QEnums::DisplayMode mode);

    static QString getDefaultBackgroundColor() { return sDefaultBackgroundColor; }
    Q_INVOKABLE static void setDefaultBackgroundColor(const QString& color);

    static QString getDefaultTextColor() { return sDefaultTextColor; }
    Q_INVOKABLE static void setDefaultTextColor(const QString& color) { sDefaultTextColor = color; }

    Q_INVOKABLE void resetLinkColor();
    QString getLinkColor() const;
    Q_INVOKABLE void setLinkColor(const QString& color);
    static QString getCurrentLinkColor() { return sCurrentLinkColor; }
    Q_INVOKABLE static void setCurrentLinkColor(const QString& color) { sCurrentLinkColor = color; }

    explicit UserSettings(QObject* parent = nullptr);
    explicit UserSettings(const QString& fileName, QObject* parent = nullptr);
    ~UserSettings() override;

    std::function<void(const QString& access, const QString& refresh)> getTokenSetter(const QString& did);

    Q_INVOKABLE QList<BasicProfile> getUserList() const;

    // Get the user list with a surrogate profile added for adding a new user account
    Q_INVOKABLE QList<BasicProfile> getUserListWithAddAccount() const;

    QStringList getUserDidList() const;

    Q_INVOKABLE BasicProfile getUser(const QString& did) const;

    void setActiveUserDid(const QString& did);
    Q_INVOKABLE QString getActiveUserDid() const;

    void addUser(const QString& did, const QString& host);
    Q_INVOKABLE void removeUser(const QString& did);

    Q_INVOKABLE QString getHost(const QString& did) const;

    Q_INVOKABLE void setRememberPassword(const QString& did, bool enable);
    Q_INVOKABLE bool getRememberPassword(const QString& did) const;

    Q_INVOKABLE void savePassword(const QString& did, const QString& password);
    using PasswordCallback = std::function<void(const QString& password, const QString& error)>;
    void getPasswordAsync(const QString& did, PasswordCallback callback);
    Q_INVOKABLE void requestPassword(const QString& did);

    Q_INVOKABLE void setOAuthEnabled(const QString& did, bool enable);
    Q_INVOKABLE bool getOAuthEnabled(const QString& did) const;

    void setOAuthDpopKeyAlias(const QString& did, const QString& alias);
    QString getOAuthDpopKeyAlias(const QString& did) const;
    void removeOAuthDpopKeyAlias(const QString& did);

    void setPdsDpopNonce(const QString& did, const QString& nonce);
    QString getPdsDpopNonce(const QString& did) const;

    void setAuthDpopNonce(const QString& did, const QString& nonce);
    QString getAuthDpopNonce(const QString& did) const;

    QString getHandle(const QString& did) const;

    void saveDisplayName(const QString& did, const QString& displayName);
    QString getDisplayName(const QString& did) const;

    void saveAvatar(const QString& did, const QString& avatar);
    QString getAvatar(const QString& did) const;

    Q_INVOKABLE void setServiceAppView(const QString& did, const QString& service);
    Q_INVOKABLE QString getServiceAppView(const QString& did) const;
    Q_INVOKABLE QString getDefaultServiceAppView() const;
    Q_INVOKABLE QList<ATProto::ServiceInfo> getServiceAppViewList() const;

    Q_INVOKABLE void setServiceChat(const QString& did, const QString& service);
    Q_INVOKABLE QString getServiceChat(const QString& did) const;
    Q_INVOKABLE QString getDefaultServiceChat() const;

    Q_INVOKABLE void setServiceVideoHost(const QString& did, const QString& host);
    Q_INVOKABLE QString getServiceVideoHost(const QString& did) const;
    Q_INVOKABLE QString getDefaultServiceVideoHost() const;

    Q_INVOKABLE void setServiceVideoDid(const QString& did, const QString& serviceDid);
    Q_INVOKABLE QString getServiceVideoDid(const QString& did) const;
    Q_INVOKABLE QString getDefaultServiceVideoDid() const;

    Q_INVOKABLE void setServiceModeration(const QString& did, const QString& service);
    Q_INVOKABLE QString getServiceModeration(const QString& did) const;
    Q_INVOKABLE QString getDefaultServiceModeration() const;

    void saveSession(const ATProto::ComATProtoServer::Session& session);
    ATProto::ComATProtoServer::Session getSession(const QString& did) const;
    std::optional<ATProto::ComATProtoServer::Session> getSavedSession(const QString& did) const;

    void saveTokens(const QString& did, const QString& accessJwt, const QString& refreshJwt);
    Q_INVOKABLE void clearTokens(const QString& did);
    void clearCredentials(const QString& did);

    void saveSyncTimestamp(const QString& did, QDateTime timestamp);
    QDateTime getSyncTimestamp(const QString& did) const;

    void saveSyncCid(const QString& did, const QString& cid);
    QString getSyncCid(const QString& did) const;

    void saveSyncOffsetY(const QString& did, int offsetY);
    int getSyncOffsetY(const QString& did) const;

    Q_INVOKABLE void setMaxRewindPages(int maxPages);
    Q_INVOKABLE int getMaxRewindPages() const;

    void setTimelineViews(const QString& did, const QJsonObject postFilters);
    QJsonObject getTimelineViews(const QString& did) const;

    // Currently these feeds are feeds pinned as favorites
    // [FAVORITES]
    void saveFeedSyncTimestamp(const QString& did, const QString& feedUri, QDateTime timestamp);
    QDateTime getFeedSyncTimestamp(const QString& did, const QString& feedUri) const;

    void saveSearchFeedSyncTimestamp(const QString& did, const QString& searchKey, QDateTime timestamp);
    QDateTime getSearchFeedSyncTimestamp(const QString& did, const QString& searchKey) const;

    void saveFeedSyncCid(const QString& did, const QString& feedUri, const QString& cid);
    QString getFeedSyncCid(const QString& did, const QString& feedUri) const;

    void saveSearchFeedSyncCid(const QString& did, const QString& searchKey, const QString& cid);
    QString getSearchFeedSyncCid(const QString& did, const QString& searchKey) const;

    void saveFeedSyncOffsetY(const QString& did, const QString& feedUri, int offsetY);
    int getFeedSyncOffsetY(const QString& did, const QString& feedUri) const;

    void saveSearchFeedSyncOffsetY(const QString& did, const QString& searchKey, int offsetY);
    int getSearchFeedSyncOffsetY(const QString& did, const QString& searchKey) const;

    void addSyncFeed(const QString& did, const QString& feedUri);
    void removeSyncFeed(const QString& did, const QString& feedUri);
    const std::unordered_set<QString>& getSyncFeeds(const QString& did) const;
    Q_INVOKABLE bool mustSyncFeed(const QString& did, const QString& feedUri) const;

    void addSyncSearchFeed(const QString& did, const QString& searchKey);
    void removeSyncSearchFeed(const QString& did, const QString& searchKey);
    const std::unordered_set<QString>& getSyncSearchFeeds(const QString& did) const;
    Q_INVOKABLE bool mustSyncSearchFeed(const QString& did, const QString& searchKey) const;

    Q_INVOKABLE void setFeedReverse(const QString& did, const QString& feedUri, bool reverse);
    Q_INVOKABLE bool getFeedReverse(const QString& did, const QString& feedUri) const;
    QStringList getFeedReverseUris(const QString& did) const;

    Q_INVOKABLE void setSearchFeedReverse(const QString& did, const QString& searchKey, bool reverse);
    Q_INVOKABLE bool getSearchFeedReverse(const QString& did, const QString& searchKey) const;
    QStringList getSearchFeedReverseKeys(const QString& did) const;

    void setGlobalFeedOrder(QEnums::FeedOrder feedOrder);
    QEnums::FeedOrder getGlobalFeedOrder() const;

    Q_INVOKABLE void setFeedViewMode(const QString& did, const QString& feedUri, QEnums::ContentMode mode);
    Q_INVOKABLE QEnums::ContentMode getFeedViewMode(const QString& did, const QString& feedUri) const;
    QStringList getFeedViewModeUris(const QString& did) const;

    Q_INVOKABLE void setSearchFeedViewMode(const QString& did, const QString& searchKey, QEnums::ContentMode mode);
    Q_INVOKABLE QEnums::ContentMode getSearchFeedViewMode(const QString& did, const QString& searchKey) const;
    QStringList getSearchFeedViewModeSearchKeys(const QString& did) const;

    Q_INVOKABLE void setFeedHideReplies(const QString& did, const QString& feedUri, bool hide);
    Q_INVOKABLE bool getFeedHideReplies(const QString& did, const QString& feedUri) const;
    QStringList getFeedHideRepliesUris(const QString& did) const;

    Q_INVOKABLE void setFeedHideFollowing(const QString& did, const QString& feedUri, bool hide);
    Q_INVOKABLE bool getFeedHideFollowing(const QString& did, const QString& feedUri) const;
    QStringList getFeedHideFollowingUris(const QString& did) const;

    void setUserOrderedPinnedFeeds(const QString& did, QStringList favoriteKeys);
    QStringList getUserOrderedPinnedFeed(const QString& did) const;
    // [FAVORITES]

    Q_INVOKABLE void updateLastSignInTimestamp(const QString& did);
    Q_INVOKABLE QDateTime getLastSignInTimestamp(const QString& did) const;

    // For the home feed (following), the URI is "home"
    // For search feeds, the URI is the search name
    Q_INVOKABLE void setLastViewedFeed(const QString& did, const QString& uri);
    Q_INVOKABLE QString getLastViewedFeed(const QString& did) const;

    Q_INVOKABLE void setStartLastViewedFeed(const QString& did, bool startLastViewedFeed);
    Q_INVOKABLE bool getStartLastViewedFeed(const QString& did) const;

    Q_INVOKABLE void setHomeFeedUri(const QString& did, const QString& uri);
    Q_INVOKABLE QString getHomeFeedUri(const QString& did) const;

    void setHideLists(const QString& did, const QStringList& listUris);
    QStringList getHideLists(const QString& did) const;

    // listUri can be "following" for label prefs for your following list
    void setContentLabelPref(
        const QString& did, const QString& listUri, const QString& labelerDid,
        const QString& labelId, QEnums::ContentPrefVisibility pref) override;

    QEnums::ContentPrefVisibility getContentLabelPref(
        const QString& did, const QString& listUri,
        const QString& labelerDid, const QString& labelId) const  override;

    void removeContentLabelPref(const QString& did, const QString& listUri, const QString& labelerDid,
                                const QString& labelId) override;

    void removeContentLabelPrefList(const QString& did, QString listUri) override;

    // tuple: listUri, labelerDid, labelId
    std::vector<std::tuple<QString, QString, QString>> getContentLabelPrefKeys(const QString& did) const override;

    QStringList getContentLabelPrefListUris(const QString& did) const override;

    void setContentFilterStatsEnabled(bool enabled);
    bool getContentFilterStatsEnabled();

    void setBookmarks(const QString& did, const QStringList& bookmarks);
    QStringList getBookmarks(const QString& did) const;

    void setMutedRepostsMigrationAttempts(const QString& did, int attempts);
    int getMutedRepostsMigrationAttempts(const QString& did) const;

    // Legacy
    QStringList getMutedWords(const QString& did) const;
    void removeMutedWords(const QString& did);

    UriWithExpirySet* getBlocksWithExpiry();
    UriWithExpirySet* getBlocksWithExpiry(const QString& did);
    void addBlockWithExpiry(const QString& did, const UriWithExpiry& block);
    bool removeBlockWithExpiry(const QString& did, const QString& blockUri);

    UriWithExpirySet* getMutesWithExpiry();
    UriWithExpirySet* getMutesWithExpiry(const QString& did);
    void addMuteWithExpiry(const QString& did, const UriWithExpiry& mute);
    bool removeMuteWithExpiry(const QString& did, const QString& muteDid);
    const UriWithExpiry* getMuteWithExpiry(const QString& did, const QString& muteDid);

    Q_INVOKABLE void setDisplayMode(QEnums::DisplayMode displayMode);
    Q_INVOKABLE QEnums::DisplayMode getDisplayMode() const;

    Q_INVOKABLE void resetBackgroundColor();
    void setBackgroundColor(const QString& color);
    QString getBackgroundColor() const;

    Q_INVOKABLE void resetTextColor();
    void setTextColor(const QString& color);
    QString getTextColor() const;

    Q_INVOKABLE void resetAccentColor();
    void setAccentColor(const QString& color);
    QString getAccentColor() const;

    void setThreadStyle(QEnums::ThreadStyle threadStyle);
    QEnums::ThreadStyle getThreadStyle() const;

    Q_INVOKABLE void resetThreadColor();
    void setThreadColor(const QString& color);
    QString getThreadColor() const;

    void setFontScale(double scale);
    double getFontScale() const;

    Q_INVOKABLE float getDeviceFontScale() const;

    void setFavoritesBarPosition(QEnums::FavoritesBarPosition position);
    QEnums::FavoritesBarPosition getFavoritesBarPosition() const;

    void setImagePreview(QEnums::ImagePreview preview);
    QEnums::ImagePreview getImagePreview() const;

    Q_INVOKABLE void setPostButtonRelativeX(double x);
    Q_INVOKABLE double getPostButtonRelativeX() const;

    Q_INVOKABLE void setPortraitSideBarWidth(int width);
    Q_INVOKABLE int getPortraitSideBarWidth() const;

    Q_INVOKABLE void setLandscapeSideBarWidth(int width);
    Q_INVOKABLE int getLandscapeSideBarWidth() const;

    void setSideBarLocked(bool locked);
    bool getSideBarLocked() const;

    void setSideBarType(QEnums::SideBarType sideBarType);
    QEnums::SideBarType getSideBarType() const;

    void setSideBarPosition(QEnums::SideBarPosition position);
    QEnums::SideBarPosition getSideBarPosition() const;

    void setGifAutoPlay(bool autoPlay);
    bool getGifAutoPlay() const;

    void setVideoStreamingEnabled(bool enabled);
    bool getVideoStreamingEnabled() const;

    void setVideoQuality(QEnums::VideoQuality quality);
    QEnums::VideoQuality getVideoQuality() const;

    void setVideoAutoPlay(bool autoPlay);
    bool getVideoAutoPlay() const;

    void setVideoAutoLoad(bool autoLoad);
    bool getVideoAutoLoad() const;

    void setVideoSound(bool on);
    bool getVideoSound() const;

    void setVideoLoopPlay(bool loop);
    bool getVideoLoopPlay() const;

    void setGiantEmojis(bool giantEmojis);
    bool getGiantEmojis() const;

    Q_INVOKABLE void setAtmoRsvpEnabled(bool enabled);
    Q_INVOKABLE bool getAtmoRsvpEnabled() const;

    void setSonglinkEnabled(bool enabled);
    bool getSonglinkEnabled() const;

    void setInAppBrowserEnabled(bool enabled);
    bool getInAppBrowserEnabled() const;

    void setWrapLabels(bool wrap);
    bool getWrapLabels() const;

    void setShowFollowsStatus(bool show);
    bool getShowFollowsStatus() const;

    void setShowFollowsActiveStatus(bool show);
    bool getShowFollowsActiveStatus() const;

    void setShowFeedbackButtons(bool show);
    bool getShowFeedbackButtons() const;

    Q_INVOKABLE void setShowFeedbackNotice(bool show);
    Q_INVOKABLE bool getShowFeedbackNotice() const;

    Q_INVOKABLE void setRequireAltText(const QString& did, bool require);
    Q_INVOKABLE bool getRequireAltText(const QString& did) const;

    void setScriptRecognition(QEnums::Script script);
    QEnums::Script getScriptRecognition() const;

    Q_INVOKABLE void setAutoLinkCard(bool autoLinkCard);
    Q_INVOKABLE bool getAutoLinkCard() const;

    Q_INVOKABLE void setThreadAutoNumber(bool autoNumber);
    Q_INVOKABLE bool getThreadAutoNumber() const;

    void setThreadPrefix(QString prefix);
    QString getThreadPrefix() const;

    Q_INVOKABLE void setThreadAutoSplit(bool autoSplit);
    Q_INVOKABLE bool getThreadAutoSplit() const;

    void setUserHashtags(const QString& did, const QStringList& hashtags);
    QStringList getUserHashtags(const QString& did) const;

    void setSeenHashtags(const QStringList& hashtags);
    QStringList getSeenHashtags() const;

    void setOfflineUnread(const QString& did, int unread);
    int getOfflineUnread(const QString& did) const;

    void setOfflineMessageCheckTimestamp(QDateTime timestamp);
    QDateTime getOfflineMessageCheckTimestamp() const;

    void setOfflineMessageCheckRunning(bool running);
    bool isOfflineMessageCheckRunning() const;

    void setOfflineChatCheckRev(const QString& did, const QString& rev);
    QString getOfflineChatCheckRev(const QString& did) const;

    void setOfflineJoinRequestCheck(const QString& did, const QDateTime timestamp);
    QDateTime getOfflineJoinRequestCheck(const QString& did) const;

    void setCheckOfflineChat(const QString& did, bool check);
    bool mustCheckOfflineChat(const QString& did) const;

    void resetNextNotificationId();
    int getNextNotificationId();

    Q_INVOKABLE void setNewLabelNotifications(const QString& did, bool enable);
    Q_INVOKABLE bool getNewLabelNotifications(const QString& did) const;

    Q_INVOKABLE void setNotificationsWifiOnly(bool enable);
    Q_INVOKABLE bool getNotificationsWifiOnly() const;

    Q_INVOKABLE void setNotificationsForAllAccounts(const QString& did, bool enable);
    Q_INVOKABLE bool getNotificationsForAllAccounts(const QString& did) const;

    Q_INVOKABLE bool getShowQuotesWithBlockedPost(const QString& did) const;
    Q_INVOKABLE void setShowQuotesWithBlockedPost(const QString& did, bool show);

    Q_INVOKABLE bool getShowFollowedReposts(const QString& did) const;
    Q_INVOKABLE void setShowFollowedReposts(const QString& did, bool show);

    Q_INVOKABLE bool getShowSelfReposts(const QString& did) const;
    Q_INVOKABLE void setShowSelfReposts(const QString& did, bool show);

    Q_INVOKABLE bool getHideRepliesInThreadFromUnfollowed(const QString did) const;
    Q_INVOKABLE void setHideRepliesInThreadFromUnfollowed(const QString& did, bool hide);

    Q_INVOKABLE bool getAssembleThreads(const QString& did) const;
    Q_INVOKABLE void setAssembleThreads(const QString& did, bool assemble);

    Q_INVOKABLE QEnums::ReplyOrder getReplyOrder(const QString& did) const;
    Q_INVOKABLE void setReplyOrder(const QString& did, QEnums::ReplyOrder replyOrder);

    Q_INVOKABLE bool getReplyOrderThreadFirst(const QString& did) const;
    Q_INVOKABLE void setReplyOrderThreadFirst(const QString& did, bool threadFirst);

    Q_INVOKABLE bool getRewindToLastSeenPost(const QString& did) const;
    Q_INVOKABLE void setRewindToLastSeenPost(const QString& did, bool rewind);

    Q_INVOKABLE bool getReverseTimeline(const QString& did) const;
    Q_INVOKABLE void setReverseTimeline(const QString& did, bool reverse);

    QStringList getRecentGifs(const QString& did) const; // Returns list of GIF id's
    void setRecentGifs(const QString& did, const QStringList& gifIds);

    QStringList getRecentGiphyGifs(const QString& did) const; // Returns list of GIF id's
    void setRecentGiphyGifs(const QString& did, const QStringList& gifIds);

    QStringList getRecentKlipyGifs(const QString& did) const; // Returns list of GIF id's
    void setRecentKlipyGifs(const QString& did, const QStringList& gifIds);

    QStringList getLastSearches(const QString& did) const;
    void setLastSearches(const QString& did, const QStringList& lastSearches);

    QStringList getLastProfileSearches(const QString& did) const;
    void setLastProfileSearches(const QString& did, const QStringList& lastDids);

    Q_INVOKABLE QEnums::ContentVisibility getSearchAdultOverrideVisibility(const QString& did);
    Q_INVOKABLE void setSearchAdultOverrideVisibility(const QString& did, QEnums::ContentVisibility visibility);

    bool getShowTrendingTopics() const;
    void setShowTrendingTopics(bool show);

    bool getShowSuggestedFeeds() const;
    void setShowSuggestedFeeds(bool show);

    bool getShowSuggestedUsers() const;
    void setShowSuggestedUsers(bool show);

    bool getShowSuggestedStarterPacks() const;
    void setShowSuggestedStarterPacks(bool show);

    QString getDefaultPostLanguage(const QString& did) const;
    void setDefaultPostLanguage(const QString& did, const QString& language);

    QStringList getUsedPostLanguages(const QString& did) const;
    void setUsedPostLanguages(const QString& did, const QStringList& languages);

    // Returns a sorted list
    Q_INVOKABLE QStringList getContentLanguages(const QString& did) const;
    Q_INVOKABLE void setContentLanguages(const QString& did, const QStringList& languages);

    // Returns a sorted list
    Q_INVOKABLE QStringList getExcludeDetectLanguages(const QString& did) const;
    Q_INVOKABLE void setExcludeDetectLanguages(const QString& did, const QStringList& languages);

    Q_INVOKABLE bool getShowUnknownContentLanguage(const QString& did) const;
    Q_INVOKABLE void setShowUnknownContentLanguage(const QString& did, bool show);

    bool getDefaultLanguageNoticeSeen() const;
    void setDefautlLanguageNoticeSeen(bool seen);

    Q_INVOKABLE bool getShowLanguageTags() const;
    Q_INVOKABLE void setShowLanguageTags(bool show);

    bool getShowTranslateLink() const;
    void setShowTranslateLink(bool show);

    // Returns a sorted list
    Q_INVOKABLE QStringList getExcludeTranslateLanguages(const QString& did) const;
    Q_INVOKABLE void setExcludeTranslateLanguages(const QString& did, const QStringList& languages);
    Q_INVOKABLE bool isExcludedTranslateLanguage(const QString& did, const QString& code) const;

    Q_INVOKABLE QEnums::LanguageDetectionMethod getLanguageDetectionMethod() const;
    Q_INVOKABLE void setLanguageDetectionMethod(QEnums::LanguageDetectionMethod method);

    Q_INVOKABLE QEnums::TranslateApp getTranslateApp() const;
    Q_INVOKABLE void setTranslateApp(QEnums::TranslateApp app);

    QDate getAnniversaryNoticeDate(const QString& did) const override;
    void setAnniversaryNoticeDate(const QString& did, QDate date) override;

    const QJsonDocument getFocusHashtags(const QString& did) const;
    void setFocusHashtags(const QString& did, const QJsonDocument& jsonHashtags);

    QStringList getLabels(const QString& did, const QString& labelerDid) const override;
    void setLabels(const QString& did, const QString& labelerDid, const QStringList labels) override;
    void removeLabels(const QString& did, const QString& labelerDid) override;
    bool containsLabeler(const QString& did, const QString& labelerDid) const override;

    bool getFixedLabelerEnabled(const QString& did, const QString& labelerDid) const override;
    void setFixedLabelerEnabled(const QString& did, const QString& labelerDid, bool enabled) override;

    SearchFeed::List getPinnedSearchFeeds(const QString& did) const;
    void setPinnedSearchFeeds(const QString& did, const SearchFeed::List& searchFeeds);

    QString getDeviceId(); // for Bluesky drafts

    Q_INVOKABLE DraftPosts::StorageType getDraftStorageType() const;
    Q_INVOKABLE void setDraftStorageType(DraftPosts::StorageType storageType);

    QDateTime getLastDraftOrphanCheck(const QString& did) const;
    void updateLastDraftOrphanCheck(const QString& did);

    void sync();
    void syncLater();

signals:
    void serviceAppViewChanged(QString did);
    void serviceChatChanged(QString did);
    void serviceVideoHostChanged(QString did);
    void serviceVideoDidChanged(QString did);
    void serviceModerationChanged(QString did);
    void feedHideRepliesChanged(QString did, QString feedUri);
    void feedHideFollowingChanged(QString did, QString feedUri);

    // NOTE: these signals are also emited on restore of settings.
    // This signals trigger a settings change (QML ELEMENT property) that must be picked up immediately.
    // When you add a new signal, add emit to UserSettings::load
    void contentLanguageFilterChanged();
    void backgroundColorChanged();
    void textColorChanged();
    void accentColorChanged();
    void linkColorChanged();
    void threadStyleChanged();
    void threadColorChanged();
    void threadPrefixChanged();
    void fontScaleChanged();
    void favoritesBarPositionChanged();
    void imagePreviewChanged();
    void contentFilterStatsEnabledChanged();
    void giantEmojisChanged();
    void songlinkEnabledChanged();
    void inAppBrowserEnabledChanged();
    void wrapLabelsChanged();
    void showFollowsStatusChanged();
    void showFollowsActiveStatusChanged();
    void showFeedbackButtonsChanged();
    void sideBarLockedChanged();
    void sideBarTypeChanged();
    void sideBarPositionChanged();
    void gifAutoPlayChanged();
    void videoSoundChanged();
    void videoAutoPlayChanged();
    void videoAutoLoadChanged();
    void videoLoopPlayChanged();
    void videoQualityChanged();
    void videoStreamingEnabledChanged();
    void scriptRecognitionChanged();
    void showTrendingTopicsChanged();
    void showSuggestedFeedsChanged();
    void showSuggestedUsersChanged();
    void showSuggestedStarterPacksChanged();
    void blocksWithExpiryChanged();
    void mutesWithExpiryChanged();
    void notificationsForAllAccountsChanged();
    void globalFeedOrderChanged();
    void showTranslateLinkChanged();
    void syncFeedChanged(const QString& did, const QString& feedUri);
    void syncSearchFeedChanged(const QString& did, const QString& searchKey);
    void rewindToLastSeenPostChanged(const QString& did);
    void homeFeedUriChanged(const QString& did);
    void passwordRetrieved(const QString& did, const QString& password, const QString& error);
    void passwordStorageError(const QString& did, const QString& error);

private:
    bool isValidKeyPart(const QString& keyPart) const;
    QString key(const QString& did, const QString& subkey) const;
    QString key(const QString& did, const QString& subkey1, const QString& subkey2) const;
    QString uriKey(const QString& did, const QString& subkey, QString uri) const;
    QString displayKey(const QString& key) const;
    QString labelsKey(const QString& did, const QString& labelerDid) const;
    QString fixedLabelerKey(const QString& did, const QString& labelerDid) const;
    QString labelPolicyKey(const QString& did, QString listUri, const QString& labelerDid,
                           const QString& labelId) const;
    void cleanup();
    void deletePassword(const QString& did);
    void readPassword(const QString& did, PasswordCallback callback);

    // Access and refresh tokens. On Linux these are stored in the system keyring.
    struct Tokens
    {
        QString mAccess;
        QString mRefresh;
    };

    Tokens getTokens(const QString& did) const;
    void setTokens(const QString& did, const QString& access, const QString& refresh);
    void removeTokens(const QString& did);

    QStringList getFeedViewUris(const QString& did, const QString& feedKey) const;
    QStringList getSearchFeedViewSearchKeys(const QString& did, const QString& feedKey) const;

    QSettings mSettings;
    PasswordEncryption mEncryption;

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    Tokens loadTokens(const QString& did);
    void writeTokensToKeyring(const QString& did);
    void moveTokensToSettings(const QString& did);
    void flushTokenWrites();

    std::unordered_map<QString, Tokens> mTokenCache;
    std::unordered_set<QString> mTokenWritesInFlight;
    std::unordered_set<QString> mTokenWritesDirty;
    bool mKeyringTokensUnavailable = false;
    QEventLoop* mFlushLoop = nullptr;
#endif

    std::optional<std::unordered_set<QString>> mSyncFeeds;
    std::optional<std::unordered_set<QString>> mSyncSearchFeeds;
    std::unique_ptr<UriWithExpirySet> mBlocksWithExpiry;
    std::unique_ptr<UriWithExpirySet> mMutesWithExpiry;

    // Derived from display mode
    static QEnums::DisplayMode sActiveDisplayMode; // LIGHT or DARK
    static QString sDefaultBackgroundColor;
    static QString sDefaultTextColor;
    static QString sCurrentLinkColor;

    // TODO: this cache only works for as long the calls to the settings are for the
    // same DID.
    // Cache
    mutable std::optional<bool> mHideRepliesInThreadFromUnfollowed;
    mutable std::optional<bool> mShowSelfReposts;
    mutable std::optional<bool> mShowFollowedReposts;
    mutable std::optional<bool> mShowUnknownContentLanguage;
    mutable std::optional<QStringList> mContentLanguages;
    mutable std::optional<bool> mShowQuotesWithBlockedPost;
    mutable std::optional<bool> mAssembleThreads;
};

}
