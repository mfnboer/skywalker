// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"
#include "feed_pager.h"
#include "filtered_search_post_feed_model.h"
#include "muted_words.h"

namespace Skywalker {

class SearchPostFeedModel : public AbstractPostFeedModel
{
    Q_OBJECT
    Q_PROPERTY(QList<FilteredSearchPostFeedModel*> filteredPostFeedModels READ getFilteredPostFeedModels NOTIFY filteredPostFeedModelsChanged FINAL)
    Q_PROPERTY(QEnums::FeedType feedType READ getFeedType CONSTANT FINAL)
    Q_PROPERTY(QString feedUri READ getFeedUri CONSTANT FINAL)
    Q_PROPERTY(QString feedDid READ getFeedDid CONSTANT FINAL)
    Q_PROPERTY(bool feedAcceptsInteractions READ feedAcceptsInteractions CONSTANT FINAL)
    Q_PROPERTY(QEnums::ContentMode contentMode READ getContentMode CONSTANT FINAL)

public:
    using Ptr = std::unique_ptr<SearchPostFeedModel>;
    using AddedCb = std::function<void(int added)>;

    SearchPostFeedModel(const QString& searchKey, const QString& feedName,
                        const QString& userDid,
                        const ContentFilter& contentFilter,
                        const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                        HashtagIndex& hashtags,
                        UserSettings* userSettings,
                        QObject* parent = nullptr);

    void setReverseFeed(bool reverse) override;
    void setChronological(bool chronological) override;

    Q_INVOKABLE bool isFilterModel() const { return false; }
    Q_INVOKABLE SearchPostFeedModel* getUnderlyingModel() { return this; }
    const QString& getSearchKey() const { return mSearchKey; }
    QString getFeedName() const override { return mFeedName; }
    QEnums::FeedType getFeedType() const { return QEnums::FEED_SEARCH; }
    QString getFeedUri() const { return ""; }
    QString getFeedDid() const { return ""; }
    bool feedAcceptsInteractions() const { return false; }
    QEnums::ContentMode getContentMode() const { return QEnums::CONTENT_MODE_UNSPECIFIED; }

    // Returns how many entries have been added.
    void setFeed(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed, const AddedCb& addedCb = {});
    void addFeed(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed, const AddedCb& addedCb = {});

    Q_INVOKABLE void clear() override;

    void setGetFeedInProgress(bool inProgress) override;
    void setAutoUpdateInProgress(bool inProgress) override;
    void setFeedError(const QString& error) override;
    void setFeedSyncWarning(const QString& warning) override;

    Q_INVOKABLE void getFeed(IFeedPager* pager);
    Q_INVOKABLE void getFeedNextPage(IFeedPager* pager);

    Q_INVOKABLE FilteredSearchPostFeedModel* addVideoFilter(int rowSize = 1);
    Q_INVOKABLE FilteredSearchPostFeedModel* addMediaFilter(int rowSize = 1);
    Q_INVOKABLE void deleteFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel);
    QList<FilteredSearchPostFeedModel*> getFilteredPostFeedModels() const;
    FilteredSearchPostFeedModel* getFilteredPostFeedModel(QEnums::ContentMode contentMode) const;
    AbstractPostFeedModel& getViewModel(QEnums::ContentMode contentMode);

    void refreshAllData() override;
    void refreshAllFilteredModels();
    void makeLocalFilteredModelChange(const std::function<void(LocalProfileChanges*)>& update);
    void makeLocalFilteredModelChange(const std::function<void(LocalAuthorModelChanges*)>& update);
    void makeLocalFilteredModelChange(const std::function<void(LocalPostModelChanges*)>& update);

signals:
    void filteredPostFeedModelsChanged();
    void firstPage();
    void nextPage();

private:
    struct Page : public AbstractPage
    {
        using SharedPtr = std::shared_ptr<Page>;
    };

    using PageCreatedCb = std::function<void(Page::SharedPtr)>;
    void createPage(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed, const PageCreatedCb& pageCreatedCb);
    void hydratePage(Page::SharedPtr page, const PageCreatedCb& pageCreatedCb);

    void addPageToFilteredPostModels(const Page& page, int pageSize);
    void clearFilteredPostModels();
    void setReverseFeedFilteredPostModels(bool reverse);
    void setChronologicalFilteredPostModels(bool chronological);
    void setEndOfFeedFilteredPostModels(bool endOfFeed);
    FilteredSearchPostFeedModel* addFilteredPostFeedModel(IPostFilter::Ptr postFilter, int rowSize = 1);
    FilteredSearchPostFeedModel::Ptr removeFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel);
    int findFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel) const;

    QString mSearchKey;
    QString mFeedName;

    std::vector<FilteredSearchPostFeedModel::Ptr> mFilteredPostFeedModels;
};

}
