// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "anniversary.h"
#include "author_list_model.h"

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include "desktop_notifier.h"
#endif

#include "draft_posts_model.h"
#include "edit_user_preferences.h"
#include "favorite_feeds.h"
#include "feed_pager.h"
#include "following.h"
#include "follows_activity_store.h"
#include "graph_utils.h"
#include "hashtag_index.h"
#include <sky_tools/item_store.h>
#include "labeler.h"
#include "list_list_model.h"
#include "list_store.h"
#include "muted_words.h"
#include "notification_list_model.h"
#include "post_feed_model.h"
#include "profile_store.h"
#include "session_manager.h"
#include "starter_pack_list_model.h"
#include "user_settings.h"
#include <atproto/lib/client.h>
#include <atproto/lib/plc_directory_client.h>
#include <atproto/lib/profile_master.h>
#include <atproto/lib/user_preferences.h>
#include <sky_tools/app_definitions.h>
#include <sky_tools/bsky_client_holder.h>
#include <QObject>
#include <QTimer>

namespace Skywalker {

class AtmoRsvpUtils;
class AuthorFeedModel;
class Backlinks;
class Bookmarks;
class BookmarksModel;
class Chat;
class Constellation;
class ContentGroupListModel;
class FeedListModel;
class FocusHashtags;
class ForYou;
class OAuthController;
class OzoneInbox;
class OzoneReportListModel;
class OzoneSubjectListModel;
class PostThreadModel;
class SearchPostFeedModel;
class ShareUtils;
class VerificationUtils;

class Skywalker : public IFeedPager
{
    Q_MOC_INCLUDE("bookmarks_model.h")
    Q_MOC_INCLUDE("ozone_inbox.h")
    Q_MOC_INCLUDE("share_utils.h")
    Q_MOC_INCLUDE("verification_utils.h")

    Q_OBJECT
    Q_PROPERTY(QString APP_NAME MEMBER APP_NAME CONSTANT)
    Q_PROPERTY(QString VERSION MEMBER VERSION CONSTANT)
    Q_PROPERTY(int NOTIFICATION_PAGE_SIZE MEMBER NOTIFICATION_PAGE_SIZE CONSTANT)
    Q_PROPERTY(int TIMELINE_PREPEND_PAGE_SIZE MEMBER TIMELINE_PREPEND_PAGE_SIZE CONSTANT)
    Q_PROPERTY(int TIMELINE_NEXT_PAGE_THRESHOLD MEMBER TIMELINE_NEXT_PAGE_THRESHOLD CONSTANT)
    Q_PROPERTY(int FEED_PREPEND_PAGE_SIZE MEMBER FEED_PREPEND_PAGE_SIZE CONSTANT)
    Q_PROPERTY(int QUOTE_CHAIN_PAGE_SIZE MEMBER QUOTE_CHAIN_PAGE_SIZE CONSTANT)
    Q_PROPERTY(int TILE_VIEW_ROW_SIZE MEMBER TILE_VIEW_ROW_SIZE CONSTANT)
    Q_PROPERTY(PostFeedModel* timelineModel READ getTimelineModel CONSTANT FINAL)
    Q_PROPERTY(NotificationListModel* notificationListModel READ getNotificationListModel CONSTANT FINAL)
    Q_PROPERTY(NotificationListModel* mentionListModel READ getMentionListModel CONSTANT FINAL)
    Q_PROPERTY(Chat* chat READ getChat CONSTANT FINAL)
    Q_PROPERTY(MutedWords* mutedWords READ getMutedWords CONSTANT FINAL)
    Q_PROPERTY(FocusHashtags* focusHashtags READ getFocusHashtags CONSTANT FINAL)
    Q_PROPERTY(bool autoUpdateTimelineInProgress READ isAutoUpdateTimelineInProgress NOTIFY autoUpdateTimeLineInProgressChanged FINAL)
    Q_PROPERTY(bool getTimelineInProgress READ isGetTimelineInProgress NOTIFY getTimeLineInProgressChanged FINAL)
    Q_PROPERTY(bool getPostThreadInProgress READ isGetPostThreadInProgress NOTIFY getPostThreadInProgressChanged FINAL)
    Q_PROPERTY(bool getDetailedProfileInProgress READ isGetDetailedProfileInProgress NOTIFY getDetailedProfileInProgressChanged FINAL)
    Q_PROPERTY(BasicProfile user READ getUser NOTIFY userChanged FINAL)
    Q_PROPERTY(OzoneInbox* ozoneInbox READ getOzoneInbox CONSTANT FINAL)
    Q_PROPERTY(int unreadNotificationCount READ getUnreadNotificationCount WRITE setUnreadNotificationCount NOTIFY unreadNotificationCountChanged FINAL)
    Q_PROPERTY(FavoriteFeeds* favoriteFeeds READ getFavoriteFeeds CONSTANT FINAL)
    Q_PROPERTY(bool hideVerificationBadges READ getHideVerificationBadges NOTIFY hideVerificationBadgesChanged FINAL)
    QML_ELEMENT

public:
    using Ptr = std::unique_ptr<Skywalker>;

    static constexpr const char* APP_NAME = AppDefinitions::APP_NAME;
    static constexpr const char* VERSION = AppDefinitions::VERSION;

    static constexpr int NOTIFICATION_PAGE_SIZE = 25;
    static constexpr int TIMELINE_PREPEND_PAGE_SIZE = 50;
    static constexpr int TIMELINE_NEXT_PAGE_THRESHOLD = 30; // Get next page when less posts till current end
    static constexpr int FEED_PREPEND_PAGE_SIZE = 50;
    static constexpr int QUOTE_CHAIN_PAGE_SIZE = 10;
    static constexpr int TILE_VIEW_ROW_SIZE = 3;

    explicit Skywalker(QObject* parent = nullptr);
    ~Skywalker();

    Ptr createSkywalker(const QString& did, ATProto::Client::SharedPtr bsky, QObject* parent = nullptr);
    void initNonActiveUser();

    Q_INVOKABLE void loginWithPassword(const QString host, const QString user, QString password,
                           bool rememberPassword, const QString authFactorToken,
                           bool setAdvancedSettings = false, const QString serviceAppView = "",
                           const QString serviceChat = "", const QString serviceVideoHost = "",
                           const QString serviceVideoDid = "", const QString serviceModeration = "");
    Q_INVOKABLE void loginWithOAuth(const QString host, const QString handle, const QString& did,
                                    bool setAdvancedSettings = false, const QString serviceAppView = "",
                                    const QString serviceChat = "", const QString serviceVideoHost = "",
                                    const QString serviceVideoDid = "", const QString serviceModeration = "");
    Q_INVOKABLE void loginWithOAuthFailed(const QString code, const QString error, const QString host, const QString user);
    void loginWithOAuthContinue(const QUrl& url, const QString host, const QString user,
                                 bool setAdvancedSettings, const QString serviceAppView,
                                 const QString serviceChat, const QString serviceVideoHost,
                                 const QString serviceVideoDid, const QString serviceModeration,
                                const QString& dpopKeyAlias);
    Q_INVOKABLE bool autoLogin();
    Q_INVOKABLE bool resumeAndRefreshSession();
    Q_INVOKABLE void deleteSession();
    Q_INVOKABLE void switchUser(const QString& did);
    void initUserProfile();
    Q_INVOKABLE void getUserProfileAndFollows();
    Q_INVOKABLE void getUserPreferences();
    Q_INVOKABLE void dataMigration();
    Q_INVOKABLE void syncTimeline();
    Q_INVOKABLE void handlePendingIntent();
    Q_INVOKABLE void startTimelineAutoUpdate();
    Q_INVOKABLE void stopTimelineAutoUpdate();
    Q_INVOKABLE void getTimeline(int limit, int maxPages = 20, int minEntries = 10, const QString& cursor = {}) override;
    void getTimelinePrepend(int autoGapFill = 0, int pageSize = TIMELINE_PREPEND_PAGE_SIZE, const updateTimelineCb& cb = {});
    Q_INVOKABLE void getTimelineForGap(int gapId, int autoGapFill = 0, bool userInitiated = false, const updateTimelineCb& cb = {}) override;
    Q_INVOKABLE void getTimelineNextPage(int maxPages = 20, int minEntries = 10) override;
    Q_INVOKABLE void updateTimeline(int autoGapFill, int pageSize, const updateTimelineCb& cb = {}) override;
    Q_INVOKABLE void timelineMovementEnded(int firstVisibleIndex, int lastVisibleIndex, int lastVisibleOffsetY);
    Q_INVOKABLE void syncListFeed(int modelId) override;
    Q_INVOKABLE void syncFeed(int modelId) override;
    Q_INVOKABLE void feedMovementEnded(int modelId, QEnums::ContentMode contentMode, int lastVisibleIndex, int lastVisibleOffsetY);
    Q_INVOKABLE void searchFeedMovementEnded(int modelId, const QString& searchKey, QEnums::ContentMode contentMode, int lastVisibleIndex, int lastVisibleOffsetY);

    // IFeedPager
    // Repeating default values here for calls from QML
    Q_INVOKABLE void getFeed(int modelId, int limit = 50, int maxPages = 5, int minEntries = 10, const QString& cursor = {}) override;
    Q_INVOKABLE void getFeedNextPage(int modelId, int maxPages = 5, int minEntries = 10) override;
    Q_INVOKABLE void getFeedPrepend(int modelId, int autoGapFill = 0, int limit = 50) override;
    Q_INVOKABLE void getFeedForGap(int modelId, int gapId, int autoGapFill = 0, bool userInitiated = false) override;
    Q_INVOKABLE bool updateFeed(int modelId, int autoGapFill, int limit) override;

    Q_INVOKABLE void getListFeed(int modelId, int limit = 50, int maxPages = 5, int minEntries = 10, const QString& cursor = {}) override;
    Q_INVOKABLE void getListFeedNextPage(int modelId, int maxPages = 5, int minEntries = 10) override;
    Q_INVOKABLE void getListFeedPrepend(int modelId, int autoGapFill = 0, int limit = 50) override;
    Q_INVOKABLE void getListFeedForGap(int modelId, int gapId, int autoGapFill = 0, bool userInitiated = false) override;
    Q_INVOKABLE bool updateListFeed(int modelId, int autoGapFill, int limit) override;

    Q_INVOKABLE void getPostVersionsFeed(int modelId);
    Q_INVOKABLE void getQuotesFeed(int modelId, int limit = 50, int maxPages = 5, int minEntries = 10, const QString& cursor = {});
    Q_INVOKABLE void getQuotesFeedNextPage(int modelId, int maxPages = 5, int minEntries = 10);
    Q_INVOKABLE void getQuoteChain(int modelId);
    Q_INVOKABLE void getQuoteChainNextPage(int modelId);
    Q_INVOKABLE void getAlsoLikedFeed(int modelId, const QString& cursor = {});
    Q_INVOKABLE void getAlsoLikedFeedNextPage(int modelId);
    Q_INVOKABLE void getPostThread(const QString& uri, QEnums::PostThreadType postThreadType = QEnums::POST_THREAD_NORMAL);
    Q_INVOKABLE void addPostThread(const QString& uri, int modelId, int maxPages = 20);
    Q_INVOKABLE void addOlderPostThread(int modelId);
    int createPostThreadModel(const QString& uri, QEnums::PostThreadType type);
    Q_INVOKABLE PostThreadModel* getPostThreadModel(int id) const;
    Q_INVOKABLE void removePostThreadModel(int id);
    Q_INVOKABLE void getNotifications(int limit = NOTIFICATION_PAGE_SIZE, bool updateSeen = false, bool mentionsOnly = false, bool emitLoadedSignal = false, const QString& cursor = {});
    Q_INVOKABLE void getNotificationsNextPage(bool mentionsOnly);
    Q_INVOKABLE void getDetailedProfile(const QString& author, const QString& labelPrefsListUri = {});

    // If avatar is a "image://", then the profile takes ownership of the image
    Q_INVOKABLE void updateUserProfile(const QString& displayName, const QString& description,
                                       const QString& avatar, const QString& pronouns);
    Q_INVOKABLE void updateUserStatus(const ActorStatusView& status);

    Q_INVOKABLE void clearAuthorFeed(int id);

    // IFeedPager
    Q_INVOKABLE void getAuthorFeed(int id, int limit = 50, int maxPages = 20, int minEntries = 10, const QString& cursor = {}) override;
    Q_INVOKABLE void getAuthorFeedNextPage(int id, int maxPages = 20, int minEntries = 10) override;

    Q_INVOKABLE void getAuthorLikes(int id, int limit = 50, int maxPages = 20, int minEntries = 10, const QString& cursor = {});
    Q_INVOKABLE void getAuthorLikesNextPage(int id, int maxPages = 20, int minEntries = 10);
    int createNotificationListModel();
    NotificationListModel* getNotificationListModel(int id) const;
    void removeNotificationListModel(int id);
    Q_INVOKABLE int createAuthorFeedModel(const DetailedProfile& author, QEnums::AuthorFeedFilter filter = QEnums::AUTHOR_FEED_FILTER_POSTS);
    Q_INVOKABLE const AuthorFeedModel* getAuthorFeedModel(int id) const;
    Q_INVOKABLE void removeAuthorFeedModel(int id);
    Q_INVOKABLE void getFeedGenerator(const QString& feedUri, bool viewPosts = false);
    Q_INVOKABLE void getStarterPackView(const QString& starterPackUri);
    int createSearchPostFeedModel(const QString& searchKey, const QString& feedName, bool ignoreReverseSetting = false);
    Q_INVOKABLE SearchPostFeedModel* getSearchPostFeedModel(int id) const;
    Q_INVOKABLE void removeSearchPostFeedModel(int id);
    Q_INVOKABLE void getAuthorFeedList(const QString& did, int id, const QString& cursor = {});
    Q_INVOKABLE void getAuthorFeedListNextPage(const QString& did, int id);
    Q_INVOKABLE int createFeedListModel();
    Q_INVOKABLE FeedListModel* getFeedListModel(int id) const;
    Q_INVOKABLE void removeFeedListModel(int id);
    Q_INVOKABLE void getStarterPackList(int id, int limit = 100, int maxPages = 20, int minEntries = 10, const QString& cursor = {});
    Q_INVOKABLE void getStarterPackListNextPage(int id, int limit = 100, int maxPages = 20, int minEntries = 10);
    Q_INVOKABLE int createStarterPackListModel(StarterPackListModel::Type type, const QString& atId);
    Q_INVOKABLE StarterPackListModel* getStarterPackListModel(int id) const;
    Q_INVOKABLE void removeStarterPackListModel(int id);
    Q_INVOKABLE int createOzoneReportListModel(const QString& filter);
    Q_INVOKABLE OzoneReportListModel* getOzoneReportListModel(int id);
    Q_INVOKABLE void removeOzoneReportListModel(int id);
    Q_INVOKABLE int createOzoneSubjectListModel(const QString& filter);
    Q_INVOKABLE OzoneSubjectListModel* getOzoneSubjectListModel(int id);
    Q_INVOKABLE void removeOzoneSubjectListModel(int id);
    Q_INVOKABLE int createPostFeedModel(const GeneratorView& generatorView);
    Q_INVOKABLE int createPostFeedModel(const ListViewBasic& listView);
    Q_INVOKABLE int createPostVersionsFeedModel(const QString& postUri);
    Q_INVOKABLE int createQuotePostFeedModel(const QString& quoteUri, const QString& sortOrder);
    Q_INVOKABLE int createQuoteChainPostFeedModel(const QString& quoteUri);
    Q_INVOKABLE int createAlsoLikedPostFeedModel(const QString& postUri);
    Q_INVOKABLE int createFilteredPostFeedModel(QEnums::HideReasonType hideReason, const QString& highlightColor);
    Q_INVOKABLE PostFeedModel* getPostFeedModel(int id) const;
    Q_INVOKABLE void removePostFeedModel(int id);
    Q_INVOKABLE void getAuthorList(int id, int limit = 50, int maxPages = 1, int minEntries = 1, const QString& cursor = {});
    Q_INVOKABLE void getAuthorListNextPage(int id, int limit = 50, int maxPages = 1, int minEntries = 1);
    Q_INVOKABLE int createAuthorListModel(AuthorListModel::Type type, const QString& atId);
    Q_INVOKABLE AuthorListModel* getAuthorListModel(int id) const;
    Q_INVOKABLE void removeAuthorListModel(int id);
    Q_INVOKABLE void getListList(int id, int limit = 100, int maxPages = 20, int minEntries = 10, const QString& cursor = {});
    Q_INVOKABLE void getListListNextPage(int id, int limit = 100, int maxPages = 20, int minEntries = 10);
    Q_INVOKABLE int createListListModel(ListListModel::Type type, ListListModel::Purpose purpose, const QString& atId);
    Q_INVOKABLE ListListModel* getListListModel(int id) const;
    Q_INVOKABLE void removeListListModel(int id);
    Q_INVOKABLE QString getUserDid() const { return mUserDid; }
    Q_INVOKABLE Profile getUserProfile() const { return mUserProfile; }
    Q_INVOKABLE BasicProfile getUser() const;
    Q_INVOKABLE ContentGroup getContentGroup(const QString& did, const QString& labelId) const;
    Q_INVOKABLE QEnums::ContentVisibility getContentVisibility(const ContentLabelList& contentLabels, const BasicProfile& author = {}) const;
    Q_INVOKABLE QString getContentWarning(const ContentLabelList& contentLabels, const BasicProfile& author = {}) const;
    Q_INVOKABLE QString getContentLabelerDid(const ContentLabelList& contentLabels, const BasicProfile& author = {}) const;
    Q_INVOKABLE const ContentGroupListModel* getGlobalContentGroupListModel();
    Q_INVOKABLE int createGlobalContentGroupListModel(const QString& listUri);
    Q_INVOKABLE int createContentGroupListModel(const QString& labelerDid, const LabelerPolicies& policies, const QString& listUri = {});
    Q_INVOKABLE ContentGroupListModel* getContentGroupListModel(int id) const;
    Q_INVOKABLE void removeContentGroupListModel(int id);
    Q_INVOKABLE void saveGlobalContentFilterPreferences();
    Q_INVOKABLE void saveContentFilterPreferences(ContentGroupListModel* model);
    Q_INVOKABLE ContentFilter* getContentFilter() { return &mContentFilter; }
    Q_INVOKABLE Anniversary* getAnniversary() { return &mAnniversary; }
    Q_INVOKABLE EditUserPreferences* getEditUserPreferences();
    Q_INVOKABLE void saveUserPreferences();
    Q_INVOKABLE void saveFavoriteFeeds();
    Q_INVOKABLE void loadMutedWords();
    Q_INVOKABLE void saveMutedWords(std::function<void()> okCb = {});
    Q_INVOKABLE void loadHashtags();
    void saveHashtags();

    // NOTE: destroys the previous model
    Q_INVOKABLE BookmarksModel* createBookmarksModel();
    BookmarksModel* getBookmarksModel();
    Q_INVOKABLE void deleteBookmarksModel();

    const ATProto::UserPreferences& userPreferences() const { return mUserPreferences; }
    Q_INVOKABLE UserSettings* getUserSettings() { return &mUserSettings; }
    Q_INVOKABLE SessionManager* getSessionManager() { return &mSessionManager; }
    Q_INVOKABLE ShareUtils* getShareUtils();
    Q_INVOKABLE VerificationUtils* getVerificationUtils();
    Q_INVOKABLE void showStatusMessage(const QString& msg, QEnums::StatusLevel level, int seconds = 0);
    Q_INVOKABLE void clearStatusMessage();

    Q_INVOKABLE bool isSignedIn() const { return !mUserDid.isEmpty(); }
    Q_INVOKABLE void signOut();

    Q_INVOKABLE void refreshAllModels();
    void makeLocalModelChange(const std::function<void(LocalProfileChanges*)>& update);
    void makeLocalModelChange(const std::function<void(LocalPostModelChanges*)>& update);
    void makeLocalModelChange(const std::function<void(LocalAuthorModelChanges*)>& update);
    void makeLocalModelChange(const std::function<void(LocalFeedModelChanges*)>& update);
    void makeLocalModelChange(const std::function<void(LocalListModelChanges*)>& update);

    void addFeedInteraction(const QString& feedDid, ATProto::AppBskyFeed::Interaction::EventType event,
                            const QString& postUri, const QString& feedContext);
    void removeFeedInteraction(const QString& feedDid, ATProto::AppBskyFeed::Interaction::EventType event,
                               const QString& postUri);

    PostFeedModel* getTimelineModel() { return &mTimelineModel; }
    NotificationListModel* getNotificationListModel() { return &mNotificationListModel; }
    NotificationListModel* getMentionListModel() { return &mMentionListModel; }
    Chat* getChat();
    Q_INVOKABLE Bookmarks* getBookmarks();
    MutedWords* getMutedWords() { return &mMutedWords; }
    FocusHashtags* getFocusHashtags() { return mFocusHashtags.get(); }
    OzoneInbox* getOzoneInbox() { return mOzoneInbox.get(); };

    void setAutoUpdateTimelineInProgress(bool inProgress);
    bool isAutoUpdateTimelineInProgress() const { return mAutoUpdateTimelineInProgress; }
    void setGetTimelineInProgress(bool inProgress);
    bool isGetTimelineInProgress() const override;
    void setGetPostThreadInProgress(bool inProgress);
    bool isGetPostThreadInProgress() const { return mGetPostThreadInProgress; }
    void incGetDetailedProfileInProgress();
    void decGetDetailedProfileInProgress();
    bool isGetDetailedProfileInProgress() const { return mGetDetailedProfileInProgress > 0; }
    const QString getAvatarUrl() const { return mUserProfile.getAvatarUrl(); }
    int getUnreadNotificationCount() const { return mUnreadNotificationCount; }
    void setUnreadNotificationCount(int unread);
    Following* getFollowing() { return &mFollowing; }
    Q_INVOKABLE FollowsActivityStore* getFollowsActivityStore() { return &mFollowsActivityStore; }
    Q_INVOKABLE ListStore* getTimelineHide() { return &mTimelineHide; }
    ProfileListItemStore& getMutedReposts() { return mMutedReposts; }
    ATProto::Client* getBskyClient() const { return mBsky.get(); }
    Q_INVOKABLE BskyClientHolder getBskyClientHolder() const { return BskyClientHolder{mBsky}; }
    ATProto::PlcDirectoryClient& getPlcDirectory() { return *mPlcDirectory; }
    HashtagIndex& getUserHashtags() { return mUserHashtags; }
    HashtagIndex& getSeenHashtags() { return mSeenHashtags; }
    FavoriteFeeds* getFavoriteFeeds() { return &mFavoriteFeeds; }
    std::unique_ptr<DraftPostsModel> createDraftPostsModel();
    void saveUserPreferences(const ATProto::UserPreferences& prefs, std::function<void()> okCb = nullptr);
    bool getHideVerificationBadges() const { return mUserPreferences.getVerificationPrefs().mHideBadges; };

signals:
    void deleted();
    void skywalkerCreated(const QString& did, Skywalker* skywalker);
    void skywalkerDestroyed(const QString& did);
    void loginOk();
    void loginFailed(QString error, QString msg, bool useOAuth, const QString host, QString handle, QString password);
    void loginOAuthRedirect(QUrl url, QString host, QString user);
    void loginOAuthContinue();
    void resumeSessionOk();
    void resumeSessionFailed(QString error);
    void sessionDeleted();
    void timelineSyncStart(int pages, QDateTime rewindTimestamp);
    void timelineSyncProgress(int pages, QDateTime timestamp);
    void timelineSyncOK(int index, int offsetY);
    void timelineSyncFailed();
    void timelineResumed(int index, int offsetY);
    void gapFilled(int gapEndIndex);
    void feedSyncStart(int modelId, int pages, QDateTime rewindTimestamp);
    void feedSyncProgress(int modelId, int pages, QDateTime timestamp);
    void feedSyncOk(int modelId, int index, int offsetY);
    void feedSyncFailed(int modelId);
    void feedGapFilled(int modelId, int gapEndIndex);
    void getUserProfileOK();
    void getUserProfileFailed(QString error);
    void getUserPreferencesOK();
    void getUserPreferencesFailed(QString error);
    void dataMigrationStatus(QString status);
    void dataMigrationDone();
    void autoUpdateTimeLineInProgressChanged();
    void getTimeLineInProgressChanged();
    void getDetailedProfileInProgressChanged();
    void sessionExpired(QString error);
    void getAuthorFeedOk(int modelId);
    void getAuthorFeedFailed(int modelId, QString error, QString msg);
    void statusMessage(QString userDid, QString msg, QEnums::StatusLevel level = QEnums::STATUS_LEVEL_INFO, int seconds = 0);
    void statusClear();
    void postThreadOk(QString did, int id, int postEntryIndex);
    void userChanged();
    void unreadNotificationCountChanged();
    void unreadNotificationsLoaded(bool mentionsOnly, int indexOldestUnread);
    void getDetailedProfileOK(QString userDid, DetailedProfile profile, QString labelPrefsListUri);
    void getFeedGeneratorOK(QString userDid, GeneratorView generatorView, bool viewPosts);
    void getStarterPackViewOk(QString userDid, StarterPackView starterPack);
    void getPostThreadInProgressChanged();
    void hideVerificationBadgesChanged();
    void sharedTextReceived(QString text); // Shared from another app
    void sharedImageReceived(QString source, QString gifTempFileName, QString text); // Shared from another app
    void sharedVideoReceived(QUrl url, QString text); // Shared from another app
    void sharedDmTextReceived(QString text); // Shared from another app
    void showNotifications(); // Action received from clicking an app notification
    void showDirectMessages(); // Action received from clicking an app notification
    void showLinkReceived(QString uri); // Action received from the user clicking on a bsky link outside the app
    void bskyClientDeleted();
    void signedOut();
    void anniversary();
    void appPaused();
    void appResumed();

private:
    Skywalker(const QString& did, ATProto::Client::SharedPtr bsky, QObject* parent = nullptr);

    void getAuthorRepostFeed(int id, int limit = ATProto::PostMaster::MAX_GET_REPOSTS, const QString& cursor = {});
    void getLabelersAuthorList(int modelId);
    void getActiveFollowsAuthorList(int modelId, const QString& cursor);
    void getFollowsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getFollowersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getKnownFollowersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getBlocksAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getMutesAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getActivitySubscriptionsAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getSuggestionsAuthorList(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getLikesAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getRepostsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getVerificationsAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getListMembersAuthorList(const QString& atId, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getListListAll(const QString& atId, QEnums::ListPurpose purpose, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getListListWithMembershipAll(const QString& atId, QEnums::ListPurpose purpose, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getListListBlocks(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getListListMutes(int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getStarterPackListAll(const QString& did, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getStarterPackListWithMembershipAll(const QString& did, int limit, int maxPages, int minEntries, const QString& cursor, int modelId);
    void getQuoteChain(int modelId, const QString& nextPostUri, std::deque<Post> quoteChain);
    void setQuoteChainInModel(int modelId, std::deque<Post> quoteChain);
    void signalGetUserProfileOk(ATProto::AppBskyActor::ProfileViewDetailed::SharedPtr user);
    void syncTimeline(QDateTime tillTimestamp, const QString& cid, int maxPages = 40, const QString& cursor = {});
    bool syncPageHasNewPosts(const ATProto::AppBskyFeed::OutputFeed::SharedPtr& feed, const PostFeedModel& model) const;

    using SyncPageProcessedCb = std::function<void(const QString& cursor)>;
    void processSyncPage(ATProto::AppBskyFeed::OutputFeed::SharedPtr feed, PostFeedModel& model,
                            QDateTime tillTimestamp, const QString& cid, int maxPages,
                            const QString& cursor, bool chronoCheck,
                            const SyncPageProcessedCb& syncPageProcessedCb);
    void processSyncPageContinue(PostFeedModel& model,
                                 QDateTime tillTimestamp, const QString& cid, int maxPages,
                                 const QString& cursor, bool chronoCheck,
                                 const SyncPageProcessedCb& syncPageProcessedCb);

    void finishTimelineSync(int index);
    void finishTimelineSyncFailed();
    void syncListFeed(int modelId, QDateTime tillTimestamp, const QString& cid, int maxPages = 40, const QString& cursor = {});
    void syncFeed(int modelId, QDateTime tillTimestamp, const QString& cid, int maxPages = 40, const QString& cursor = {});
    void finishFeedSync(int modelId, int index);
    void finishFeedSyncFailed(int modelId);
    void updatePostIndexedSecondsAgo();
    void startRefreshTimers();
    void stopRefreshTimers();
    void updateUser(const QString& did, const QString& host);
    ATProto::ProfileMaster& getProfileMaster();
    std::optional<ATProto::ComATProtoServer::Session> getSavedSession() const;
    void saveLoggedOutvisibility();
    void saveAutomatedAccount();
    void saveSyncTimestamp(int postIndex, int offsetY);
    void saveFeedSyncTimestamp(AbstractPostFeedModel& model, const QString& feedUri, int postIndex, int offsetY);
    void saveSearchFeedSyncTimestamp(AbstractPostFeedModel& model, const QString& searchKey, int postIndex, int offsetY);
    void shareImage(const QString& contentUri, const QString& text);
    void shareVideo(const QString& contentUri, const QString& text);
    void updateFavoriteFeeds();
    void loadTimelineHide();
    void loadTimelineHide(QStringList uris);
    void loadContentFilterPolicies();
    void loadContentFilterPolicies(QStringList uris);
    void loadTrustedVerifiers();
    void loadTrustedVerifiersContinue(const QString& uri);
    void handleTrustedVerifiersError(const QString& error, const QString& msg);
    void loadMutedReposts();
    void loadMutedRepostsContinue(const QString& uri, int maxPages = 10, const QString& cursor = {});
    void handleLoadMutedRepostsError(const QString& error, const QString& msg);
    void initLabelers();
    void loadLabelSettings();
    void removeLabelerSubscriptions(const std::unordered_set<QString>& dids);
    void handleAppStateChange(Qt::ApplicationState state);
    void pauseApp();
    void resumeApp();
    bool appIsPaused() const;
    void callWhenRunning(const std::function<void()>& cb);
    void setAnniversaryDate();
    void checkAnniversary();
    void checkDraftOrphanedMedia();
    void updateServiceAppView(const QString& did);
    void updateServiceChat(const QString& did);
    void updateServiceVideoHost(const QString& did);
    void updateServiceVideoDid(const QString& did);
    void updateServiceModeration(const QString& did);
    void updateAdvancedSettings(const QString& did,
                                bool setAdvancedSettings, const QString& serviceAppView,
                                const QString& serviceChat, const QString& serviceVideoHost,
                                const QString& serviceVideoDid, const QString& serviceModeration);
    void updateGlobalFeedOrder();
    void updateContentFilterStats();
    void handleShowLink(const QString& url);
    ATProto::PostMaster* postMaster();
    ForYou* getForYou();
    Constellation* getConstellation();
    Backlinks* getBacklinks();
    AtmoRsvpUtils* getAtmoRsvpUtils();

    template<typename ModelType>
    int addModelToStore(ModelType::Ptr model, ItemStore<typename ModelType::Ptr>& store);

    ATProto::Client::SharedPtr mBsky;
    ATProto::PlcDirectoryClient* mPlcDirectory = nullptr;
    std::unique_ptr<ATProto::PostMaster> mPostMaster;
    std::unique_ptr<ForYou> mForYou;
    std::unique_ptr<Constellation> mConstellation;
    std::unique_ptr<Backlinks> mBacklinks;
    std::unique_ptr<AtmoRsvpUtils> mAtmoRsvpUtils;
    std::unique_ptr<VerificationUtils> mVerificationUtils;
    std::unique_ptr<OzoneInbox> mOzoneInbox;

    QString mUserDid;
    Profile mUserProfile;
    bool mIsActiveUser = true;

    bool mLoggedOutVisibility = true;
    Following mFollowing;
    FollowsActivityStore mFollowsActivityStore;
    ProfileListItemStore mMutedReposts;
    ListStore mTimelineHide;
    ATProto::UserPreferences mUserPreferences;
    std::unique_ptr<ATProto::ProfileMaster> mProfileMaster;
    std::unique_ptr<EditUserPreferences> mEditUserPreferences;
    UserSettings mUserSettings;
    SessionManager mSessionManager;

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    DesktopNotifier mDesktopNotifier;
#endif

    ListStore mContentFilterPolicies;
    ContentFilter mContentFilter;
    ContentFilterShowAll mContentFilterShowAll;
    std::unique_ptr<ContentGroupListModel> mGlobalContentGroupListModel;

    std::unique_ptr<BookmarksModel> mBookmarksModel;
    MutedWords mMutedWords;
    MutedWordsNoMutes mMutedWordsNoMutes;
    std::unique_ptr<FocusHashtags> mFocusHashtags;
    GraphUtils mGraphUtils;

    bool mAutoUpdateTimelineInProgress = false;
    bool mGetPostThreadInProgress = false;
    bool mSignOutInProgress = false;
    Qt::ApplicationState mAppState = Qt::ApplicationInactive;

    QTimer mTimelineUpdateTimer;
    QDateTime mTimelineUpdatePaused;

    // NOTE: update makeLocalModelChange() when you add models
    ItemStore<std::unique_ptr<PostThreadModel>> mPostThreadModels;
    ItemStore<std::unique_ptr<AuthorFeedModel>> mAuthorFeedModels;
    ItemStore<std::unique_ptr<SearchPostFeedModel>> mSearchPostFeedModels;
    ItemStore<AuthorListModel::Ptr> mAuthorListModels;
    ItemStore<ListListModel::Ptr> mListListModels;
    ItemStore<std::unique_ptr<FeedListModel>> mFeedListModels;
    ItemStore<StarterPackListModel::Ptr> mStarterPackListModels;
    ItemStore<PostFeedModel::Ptr> mPostFeedModels;
    ItemStore<std::unique_ptr<ContentGroupListModel>> mContentGroupListModels;
    ItemStore<std::unique_ptr<OzoneReportListModel>> mOzoneReportListModels;
    ItemStore<std::unique_ptr<OzoneSubjectListModel>> mOzoneSubjectListModels;
    ItemStore<NotificationListModel::Ptr> mNotificationListModels;
    NotificationListModel mNotificationListModel; // All notifications
    NotificationListModel mMentionListModel; // Mentions only
    std::unique_ptr<Chat> mChat;
    std::unique_ptr<Bookmarks> mBookmarks;
    std::unique_ptr<ShareUtils> mShareUtils;

    int mGetDetailedProfileInProgress = 0;
    int mUnreadNotificationCount = 0;

    HashtagIndex mUserHashtags;
    HashtagIndex mSeenHashtags;
    FavoriteFeeds mFavoriteFeeds;
    Anniversary mAnniversary;
    PostFeedModel mTimelineModel;
    bool mTimelineSynced = false;
    std::unique_ptr<OAuthController> mOAuthController;
    bool mDebugLogging = false;
};

}
