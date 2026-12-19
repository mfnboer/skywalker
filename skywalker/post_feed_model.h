// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"
#include "feed_pager.h"
#include "filtered_post_feed_model.h"
#include "follows_activity_store.h"
#include "generator_view.h"
#include "interaction_sender.h"
#include "post_filter.h"
#include <atproto/lib/user_preferences.h>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace Skywalker {

class PostFeedModel : public AbstractPostFeedModel
{
    Q_OBJECT
    Q_PROPERTY(QString feedUri READ getFeedUri CONSTANT FINAL)
    Q_PROPERTY(QString feedDid READ getFeedDid CONSTANT FINAL)
    Q_PROPERTY(QEnums::FeedType feedType READ getFeedType CONSTANT FINAL)
    Q_PROPERTY(bool feedAcceptsInteractions READ feedAcceptsInteractions CONSTANT FINAL)
    Q_PROPERTY(QEnums::ContentMode contentMode READ getContentMode CONSTANT FINAL)
    Q_PROPERTY(bool languageFilterConfigured READ isLanguageFilterConfigured NOTIFY languageFilterConfiguredChanged FINAL)
    Q_PROPERTY(bool languageFilterEnabled READ isLanguageFilterEnabled WRITE enableLanguageFilter NOTIFY languageFilterEnabledChanged FINAL)
    Q_PROPERTY(LanguageList filteredLanguages READ getFilterdLanguages NOTIFY languageFilterConfiguredChanged FINAL)
    Q_PROPERTY(bool showPostWithMissingLanguage READ showPostWithMissingLanguage NOTIFY languageFilterConfiguredChanged FINAL)
    Q_PROPERTY(QList<FilteredPostFeedModel*> filteredPostFeedModels READ getFilteredPostFeedModels NOTIFY filteredPostFeedModelsChanged FINAL)

public:
    using Ptr = std::unique_ptr<PostFeedModel>;
    using AddedCb = std::function<void(int added)>;
    using PrependedCb = std::function<void(int added, int gapId)>;
    using GapFilledCb = std::function<void(int added, int gapId)>;
    using FeedVariant = std::variant<GeneratorView,
                                     ListViewBasic,
                                     QString, /* post uri */
                                     QEnums::HideReasonType>;

    explicit PostFeedModel(const QString& feedName, const FeedVariant* feedVariant,
                           const QString& userDid,
                           const IListStore& feedHide,
                           const IContentFilter& contentFilter,
                           const IMatchWords& mutedWords,
                           const FocusHashtags& focusHashtags,
                           HashtagIndex& hashtags,
                           const ATProto::UserPreferences& userPrefs,
                           UserSettings& userSettings,
                           FollowsActivityStore& followsActivityStore,
                           ATProto::Client::SharedPtr bsky,
                           QObject* parent = nullptr);

    void setReverseFeed(bool reverse) override;
    void setChronological(bool chronological) override;

    Q_INVOKABLE bool isFilterModel() const { return false; }
    Q_INVOKABLE PostFeedModel* getUnderlyingModel() { return this; }
    QString getFeedName() const override { return mFeedName; }
    const QString getFeedDid() const;
    QString getFeedUri() const;
    QEnums::FeedType getFeedType() const;
    bool feedAcceptsInteractions() const;
    void setIsHomeFeed(bool isHomeFeed) { mIsHomeFeed = isHomeFeed; }
    bool isHomeFeed() const { return mIsHomeFeed; }
    QString getPreferencesFeedKey() const;

    Q_INVOKABLE const GeneratorView getGeneratorView() const { return mGeneratorView; }
    void setFeedVariant(const GeneratorView& view) { mGeneratorView = view; }

    QEnums::ContentMode getContentMode() const { return mGeneratorView.getContentMode(); }

    Q_INVOKABLE const ListViewBasic getListView() const { return mListView; }
    void setFeedVariant(const ListViewBasic& view) { mListView = view; }

    const QString& getPostUri() const { return mPostUri; }
    void setFeedVariant(const QString& postUri) { mPostUri = postUri; }

    Q_INVOKABLE QEnums::HideReasonType getHideReason() const { return mHideReason.value_or(QEnums::HIDE_REASON_NONE); }
    void setFeedVariant(QEnums::HideReasonType reason) { mHideReason = reason; }

    bool isLanguageFilterConfigured() const; // atproto language filtering
    void enableLanguageFilter(bool enabled); // local language filtering
    bool isLanguageFilterEnabled() const { return mLanguageFilterEnabled; }
    LanguageList getFilterdLanguages() const;
    bool showPostWithMissingLanguage() const;

    const QString& getSortOrder() const { return mSortOrder; }
    void setSortOrder(const QString& sortOrder) { mSortOrder = sortOrder; }

    void setFeed(const std::deque<Post>& filteredPosts,
                 const ContentFilterStats::PostHideInfoMap* postHideInfoMap,
                 ContentFilterStats::Details& hideDetails, const AddedCb& addedCb = {});

    void setFeed(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, const AddedCb& addedCb = {});
    void addFeed(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, const AddedCb& addedCb = {});

    // Returns gap id if prepending created a gap in the feed.
    // Returns 0 otherwise.
    void prependFeed(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, const PrependedCb& prependedCb = {});

    void setFeed(ATProto::AppBskyFeed::GetQuotesOutput::SharedPtr&& feed, const AddedCb& addedCb = {});
    void addFeed(ATProto::AppBskyFeed::GetQuotesOutput::SharedPtr&& feed, const AddedCb& addedCb = {});

    void addQuoteChain(std::deque<Post> feed, const AddedCb& addedCb = {});

    void setPostViewList(ATProto::AppBskyFeed::PostView::List&& list, const AddedCb& addedCb = {});

    // Returns new gap id if the gap was not fully filled, i.e. there is a new gap.
    // Returns 0 otherwise.
    void gapFillFeed(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, int gapId, const GapFilledCb& gapFilledCb = {});

    void removeTailPosts(int size);
    void removeHeadPosts(int size);
    void removePosts(int startIndex, int size);

    QString getLastCursor() const;
    const Post* getGapPlaceHolder(int gapId) const;
    void clearLastInsertedRowIndex() { mLastInsertedRowIndex = -1; }
    int getLastInsertedRowIndex() const { return mLastInsertedRowIndex; }

    // Clear model and filter models
    void clear() override;

    // Clear model and destroy filter models
    void reset();

    void setGetFeedInProgress(bool inProgress) override;
    void setAutoUpdateInProgress(bool inProgress) override;
    void setFeedError(const QString& error) override;
    void setFeedSyncWarning(const QString& warning) override;

    Q_INVOKABLE void getFeed(IFeedPager* pager);
    Q_INVOKABLE void getFeedNextPage(IFeedPager* pager);
    Q_INVOKABLE void updateFeed(IFeedPager* pager);
    Q_INVOKABLE void getFeedForGap(IFeedPager* pager, int gapId);

    bool hasFilters() const { return !mFilteredPostFeedModels.empty(); }
    Q_INVOKABLE FilteredPostFeedModel* addAuthorFilter(const BasicProfile& profile);
    Q_INVOKABLE FilteredPostFeedModel* addHashtagFilter(const QString& hashtag);
    Q_INVOKABLE FilteredPostFeedModel* addFocusHashtagFilter(FocusHashtagEntry* focusHashtag);
    Q_INVOKABLE FilteredPostFeedModel* addVideoFilter(int rowSize = 1);
    Q_INVOKABLE FilteredPostFeedModel* addMediaFilter(int rowSize = 1);
    Q_INVOKABLE void deleteFilteredPostFeedModel(FilteredPostFeedModel* postFeedModel);
    Q_INVOKABLE void reorderFilteredPostFeedModels(const QList<FilteredPostFeedModel*>& models);
    QList<FilteredPostFeedModel*> getFilteredPostFeedModels() const;
    FilteredPostFeedModel* getFilteredPostFeedModel(QEnums::ContentMode contentMode) const;
    AbstractPostFeedModel& getViewModel(QEnums::ContentMode contentMode);
    Q_INVOKABLE void addFilteredPostFeedModelsFromSettings();

    void refreshAllData() override;
    void refreshAllFilteredModels();
    void makeLocalFilteredModelChange(const std::function<void(LocalProfileChanges*)>& update);
    void makeLocalFilteredModelChange(const std::function<void(LocalAuthorModelChanges*)>& update);
    void makeLocalFilteredModelChange(const std::function<void(LocalPostModelChanges*)>& update);

    bool addFeedInteraction(const QString& feedDid,
                            ATProto::AppBskyFeed::Interaction::EventType event,
                            const QString& postUri, const QString& feedContext);
    void removeFeedInteraction(const QString& feedDid,
                               ATProto::AppBskyFeed::Interaction::EventType event,
                               const QString& postUri);

    Q_INVOKABLE void reportOnScreen(const QString& postUri);
    Q_INVOKABLE void reportOffScreen(const QString& postUri, const QString& feedContext);

signals:
    void languageFilterConfiguredChanged();
    void languageFilterEnabledChanged();
    void filteredPostFeedModelsChanged();
    void filteredPostFeedModelAboutToBeAdded();
    void filteredPostFeedModelAdded(FilteredPostFeedModel*);
    void filteredPostFeedModelAboutToBeDeleted(int index);
    void filteredPostFeedModelDeleted(int index);
    void filteredPostFeedModelUpdated(int index);

private:
    struct Page : public AbstractPage
    {
        using SharedPtr = std::shared_ptr<Page>;
        QString mCursorNextPage;
        std::unordered_set<QString> mAddedCids;
        std::unordered_map<QString, int> mParentIndexMap;
        std::unordered_map<QString, ATProto::AppBskyFeed::ThreadgateView::SharedPtr> mRootUriToThreadgate;

        void addPost(const Post& post, bool isParent);
        bool cidAdded(const QString& cid) const { return mAddedCids.count(cid); }
        bool tryAddToExistingThread(const Post& post, const PostReplyRef& replyRef, ContentFilterStats& contentFilterStats);
        void collectThreadgate(const Post& post);
        void setThreadgates();
        void postProcessThreads(bool reverseFeed);
        void foldPosts(int startIndex, int endIndex);
        void reversePosts(int startIndex, int endIndex);
    };

    void createInteractionSender(ATProto::Client::SharedPtr bsky);
    void insertPage(const TimelineFeed::iterator& feedInsertIt, const Page& page, int pageSize, int fillGapId = 0);
    int addPage(Page::SharedPtr page);
    void chronoCheckAddPage(Page& page);

    void addPageToFilteredPostModels(const Page& page, int pageSize);
    void prependPageToFilteredPostModels(const Page& page, int pageSize);
    void gapFillFilteredPostModels(const Page& page, int pageSize, int gapId);
    void removeHeadFromFilteredPostModels(size_t headSize);
    void removeTailFromFilteredPostModels(size_t tailSize);
    void clearFilteredPostModels();
    void setReverseFeedFilteredPostModels(bool reverse);
    void setChronologicalFilteredPostModels(bool chronological);
    void setEndOfFeedFilteredPostModels(bool endOfFeed);

    FilteredPostFeedModel* addFilteredPostFeedModel(IPostFilter::Ptr postFilter, int rowSize = 1);
    void addFilteredPostFeedModel(FilteredPostFeedModel::Ptr model);
    FilteredPostFeedModel::Ptr removeFilteredPostFeedModel(FilteredPostFeedModel* postFeedModel);
    QJsonObject filteredPostFeedModelsToJson();
    int findFilteredPostFeedModel(FilteredPostFeedModel* postFeedModel) const;
    int findFilteredPostFeedModelByFilter(IPostFilter* filter) const;
    void addFilteredPostFeedModelsFromJson(const QJsonObject& json);
    bool equalModels(QList<FilteredPostFeedModel*> models) const;

    bool getFeedHideReplies() const;
    bool getFeedHideFollowing() const;
    virtual std::pair<QEnums::HideReasonType, ContentFilterStats::Details> mustHideContent(const Post& post) const override;
    bool passLanguageFilter(const Post& post) const;
    QEnums::HideReasonType mustHideReply(const Post& post, const std::optional<PostReplyRef>& replyRef) const;
    QEnums::HideReasonType mustHideQuotePost(const Post& post) const;
    void reportActivity(const Post& post);

    using PageCreatedCb = std::function<void(Page::SharedPtr)>;
    void createPage(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, const PageCreatedCb& pageCreatedCb);
    void createPage(ATProto::AppBskyFeed::GetQuotesOutput::SharedPtr&& feed, const PageCreatedCb& pageCreatedCb);
    void createPage(ATProto::AppBskyFeed::PostView::List&& list, const PageCreatedCb& pageCreatedCb);
    Page::SharedPtr makePage(ATProto::AppBskyFeed::PostView::List&& list);
    void createPageQuoteChain(TimelineFeed&& feed, const PageCreatedCb& pageCreatedCb);
    void createPageFilteredPosts(const std::deque<Post>& posts,
                                 const ContentFilterStats::Details& hideDetails,
                                 const PageCreatedCb& pageCreatedCb);
    void hydratePage(Page::SharedPtr page, const PageCreatedCb& pageCreatedCb);
    bool mustHideFilteredPost(const Post& post, const ContentFilterStats::Details& hideDetails) const;

    // Returns gap id if insertion created a gap in the feed.
    void insertFeed(ATProto::AppBskyFeed::OutputFeed::SharedPtr&& feed, int insertIndex, int fillGapId = 0,
                    const GapFilledCb& gapFilledCb = {});
    void insertFeedContinue(Page::SharedPtr page, int insertIndex, int fillGapId, const GapFilledCb& gapFilledCb);

    void addToIndices(int offset, size_t startAtIndex);
    void logIndices() const;

    bool mIsHomeFeed = false;
    const ATProto::UserPreferences& mUserPreferences;
    FollowsActivityStore& mFollowsActivityStore;
    bool mLanguageFilterEnabled = false;

    mutable std::optional<bool> mFeedHideReplies;
    mutable std::optional<bool> mFeedHideFollowing;

    // The index is the last (non-filtered) post from a received page. The cursor is to get
    // the next page.
    std::map<size_t, QString> mIndexCursorMap; // cursor to post at next index

    // Index of each gap
    std::unordered_map<int, size_t> mGapIdIndexMap;

    int mLastInsertedRowIndex = -1;
    QString mFeedName;
    GeneratorView mGeneratorView;
    ListViewBasic mListView;

    // uri of a post
    // * for posts quoting this post
    // * first post of a quote chain
    // * get post versions
    QString mPostUri;

    std::optional<QEnums::HideReasonType> mHideReason;

    std::vector<FilteredPostFeedModel::Ptr> mFilteredPostFeedModels;
    InteractionSender::Ptr mInteractionSender;
    QString mSortOrder;
};

}
