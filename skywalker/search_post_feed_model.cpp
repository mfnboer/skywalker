// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "search_post_feed_model.h"
#include "list_store.h"
#include <ranges>

namespace Skywalker {

SearchPostFeedModel::SearchPostFeedModel(const QString& searchKey, const QString& feedName,
                                         const QString& userDid,
                                         const ContentFilter& contentFilter,
                                         const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                                         HashtagIndex& hashtags,
                                         UserSettings* userSettings,
                                         QObject* parent) :
    AbstractPostFeedModel(userDid, ListStore::NULL_STORE,
                          contentFilter, mutedWords, focusHashtags, hashtags, userSettings,
                          parent),
    mSearchKey(searchKey),
    mFeedName(feedName)
{
}

void SearchPostFeedModel::setReverseFeed(bool reverse)
{
    qDebug() << "Reverse feed:" << reverse << mModelId << mSearchKey;
    AbstractPostFeedModel::setReverseFeed(reverse);
    setReverseFeedFilteredPostModels(reverse);
}

void SearchPostFeedModel::setChronological(bool chronological)
{
    qDebug() << "Set chronological:" << chronological << mModelId << mSearchKey;
    AbstractPostFeedModel::setChronological(chronological);
    setChronologicalFilteredPostModels(chronological);
}

void SearchPostFeedModel::clear()
{
    clearFilteredPostModels();

    if (!mList.empty())
    {
        beginRemoveRowsPhysical(0, mList.size() - 1);
        clearFeed();
        endRemoveRows();
    }

    qDebug() << "All posts removed";
}

void SearchPostFeedModel::setGetFeedInProgress(bool inProgress)
{
    AbstractPostFeedModel::setGetFeedInProgress(inProgress);

    for (auto& filterModel : mFilteredPostFeedModels)
        filterModel->setGetFeedInProgress(inProgress);
}

void SearchPostFeedModel::setAutoUpdateInProgress(bool inProgress)
{
    AbstractPostFeedModel::setAutoUpdateInProgress(inProgress);

    for (auto& filterModel : mFilteredPostFeedModels)
        filterModel->setAutoUpdateInProgress(inProgress);
}

void SearchPostFeedModel::setFeedError(const QString& error)
{
    AbstractPostFeedModel::setFeedError(error);

    for (auto& filterModel : mFilteredPostFeedModels)
        filterModel->setFeedError(error);
}

void SearchPostFeedModel::setFeedSyncWarning(const QString& warning)
{
    AbstractPostFeedModel::setFeedSyncWarning(warning);

    for (auto& filterModel : mFilteredPostFeedModels)
        filterModel->setFeedSyncWarning(warning);
}

void SearchPostFeedModel::getFeed(IFeedPager*)
{
    emit firstPage();
}

void SearchPostFeedModel::getFeedNextPage(IFeedPager*)
{
    emit nextPage();
}

void SearchPostFeedModel::setFeed(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed, const AddedCb& addedCb)
{
    if (!mList.empty())
        clear();

    return addFeed(std::forward<ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr>(feed), addedCb);
}

void SearchPostFeedModel::addFeed(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed, const AddedCb& addedCb)
{
    qDebug() << "Add raw posts:" << feed->mPosts.size();
    mCursor = feed->mCursor.value_or("");

    createPage(std::forward<ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr>(feed),
        [this, presence=getPresence(), addedCb](auto page){
            if (!presence)
                return;

            if (page->mFeed.empty())
            {
                qDebug() << "All posts have been filtered from page";

                // There may be posts withheld to fill complete rows in a tile views.
                // These will be added when this is the last page, even if it is empty.
                addPageToFilteredPostModels(*page, 0);

                if (mCursor.isEmpty() && !mList.empty())
                {
                    mList.back().setEndOfFeed(true);
                    const auto index = createIndex(toVisibleIndex(mList.size() - 1), 0);
                    emit dataChanged(index, index, { int(Role::EndOfFeed) });

                    setEndOfFeed(true);
                    setEndOfFeedFilteredPostModels(true);
                }

                if (addedCb)
                    addedCb(0);

                return;
            }

            const size_t newRowCount = mList.size() + page->mFeed.size();

            beginInsertRowsPhysical(mList.size(), newRowCount - 1);
            mList.insert(mList.end(), page->mFeed.begin(), page->mFeed.end());

            if (mCursor.isEmpty())
                mList.back().setEndOfFeed(true);

            endInsertRows();

            addPageToFilteredPostModels(*page, page->mFeed.size());

            if (mCursor.isEmpty())
            {
                setEndOfFeed(true);
                setEndOfFeedFilteredPostModels(true);
            }

            qDebug() << "New feed size:" << mList.size();

            if (addedCb)
                addedCb(page->mFeed.size());
        });
}

FilteredSearchPostFeedModel* SearchPostFeedModel::addVideoFilter(int rowSize)
{
    auto filter = std::make_unique<VideoPostFilter>();
    return addFilteredPostFeedModel(std::move(filter), rowSize);
}

FilteredSearchPostFeedModel* SearchPostFeedModel::addMediaFilter(int rowSize)
{
    auto filter = std::make_unique<MediaPostFilter>();
    return addFilteredPostFeedModel(std::move(filter), rowSize);
}

void SearchPostFeedModel::deleteFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel)
{
    removeFilteredPostFeedModel(postFeedModel);
}

FilteredSearchPostFeedModel::Ptr SearchPostFeedModel::removeFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel)
{
    const int index = findFilteredPostFeedModel(postFeedModel);

    if (index < 0)
    {
        qWarning() << "Could not delete filtered post feed model:" << postFeedModel->getFeedName();
        return nullptr;
    }

    // Keep unique_ptr alive till the filteredPostFeedModelsChanged has been emitted.
    // Deleting it before causes a crash when you delete a filter that is not the
    // the last, in the QML engine on Android only!
    auto deletedModel = std::move(mFilteredPostFeedModels[index]);
    mFilteredPostFeedModels.erase(mFilteredPostFeedModels.begin() + index);

    emit filteredPostFeedModelsChanged();

    return deletedModel;
}

int SearchPostFeedModel::findFilteredPostFeedModel(FilteredSearchPostFeedModel* postFeedModel) const
{
    for (auto it = mFilteredPostFeedModels.begin(); it != mFilteredPostFeedModels.end(); ++it)
    {
        if (it->get() == postFeedModel)
            return it - mFilteredPostFeedModels.begin();
    }

    return -1;
}

QList<FilteredSearchPostFeedModel*> SearchPostFeedModel::getFilteredPostFeedModels() const
{
    auto models = mFilteredPostFeedModels | std::views::transform([](auto& m){ return m.get(); });
    return QList<FilteredSearchPostFeedModel*>(models.begin(), models.end());
}

FilteredSearchPostFeedModel* SearchPostFeedModel::getFilteredPostFeedModel(QEnums::ContentMode contentMode) const
{
    auto filterMode = QEnums::contentModeToFilterMode(contentMode);

    for (auto& model : mFilteredPostFeedModels)
    {
        if (model->getContentMode() == filterMode)
            return model.get();
    }

    return nullptr;
}

AbstractPostFeedModel& SearchPostFeedModel::getViewModel(QEnums::ContentMode contentMode)
{
    if (contentMode == getContentMode())
        return *this;

    auto* model = getFilteredPostFeedModel(contentMode);

    if (model)
        return *model;

    qDebug() << "No filter model for content mode:" << contentMode;
    return *this;
}

void SearchPostFeedModel::refreshAllData()
{
    AbstractPostFeedModel::refreshAllData();
    refreshAllFilteredModels();
}

void SearchPostFeedModel::refreshAllFilteredModels()
{
    for (auto& model : mFilteredPostFeedModels)
        model->refreshAllData();
}

void SearchPostFeedModel::makeLocalFilteredModelChange(const std::function<void(LocalProfileChanges*)>& update)
{
    for (auto& model : mFilteredPostFeedModels)
        update(model.get());
}

void SearchPostFeedModel::makeLocalFilteredModelChange(const std::function<void(LocalAuthorModelChanges*)>& update)
{
    for (auto& model : mFilteredPostFeedModels)
        update(model.get());
}

void SearchPostFeedModel::makeLocalFilteredModelChange(const std::function<void(LocalPostModelChanges*)>& update)
{
    for (auto& model : mFilteredPostFeedModels)
        update(model.get());
}

void SearchPostFeedModel::createPage(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr&& feed,
                                     const PageCreatedCb& pageCreatedCb)
{
    auto page = std::make_shared<Page>();

    for (size_t i = 0; i < feed->mPosts.size(); ++i)
    {
        const auto& feedEntry = feed->mPosts[i];

        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(feedEntry->mRecord))
        {
            Post post(feedEntry);
            mContentFilterStats.reportChecked(post);

            if (auto reason = mustHideContent(post); reason.first != QEnums::HIDE_REASON_NONE)
            {
                mContentFilterStats.report(post, reason.first, reason.second);
                continue;
            }

            preprocess(post);
            page->pushPost(post);
        }
        else if (ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(feedEntry->mRecord))
        {
            const auto unknownRecord = std::get<ATProto::UnknownVariant::SharedPtr>(feedEntry->mRecord);
            qWarning() << "Unsupported post record type:" << unknownRecord->mType;
            page->pushPost(Post::createNotSupported(unknownRecord->mType));
        }
        else
        {
            qWarning() << "Unexpected post record type";
            Q_ASSERT(false);
            page->pushPost(Post::createNotSupported("UnknownRecordType"));
        }
    }

    page->chronoCheck();

    qDebug() << "Created page:" << page->mFeed.size() << "posts";
    hydratePage(page, pageCreatedCb);
}

void SearchPostFeedModel::hydratePage(Page::SharedPtr page, const PageCreatedCb& pageCreatedCb)
{
    if (isGetFeedInProgress())
    {
        qWarning() << "Feed already in progress";
        return;
    }

    mPostHydrator.clear();
    mPostHydrator.setPosts(std::move(page->mFeed));

    setGetFeedInProgress(true);
    mPostHydrator.hydratePosts([this, presence=getPresence(), page, pageCreatedCb](auto posts){
        if (!presence)
            return;

        setGetFeedInProgress(false);
        page->setPosts(std::move(posts));

        if (pageCreatedCb)
            pageCreatedCb(page);
    });
}

void SearchPostFeedModel::addPageToFilteredPostModels(const Page& page, int pageSize)
{
    for (auto& model : mFilteredPostFeedModels)
        model->addPosts(page.mFeed, pageSize, mCursor.isEmpty());
}

void SearchPostFeedModel::clearFilteredPostModels()
{
    for (auto& model : mFilteredPostFeedModels)
        model->clear();
}

void SearchPostFeedModel::setReverseFeedFilteredPostModels(bool reverse)
{
    qDebug() << "Reverse feed filtered post models:" << reverse << mModelId << mSearchKey;

    for (auto& model : mFilteredPostFeedModels)
        model->setReverseFeed(reverse);
}

void SearchPostFeedModel::setEndOfFeedFilteredPostModels(bool endOfFeed)
{
    for (auto& model : mFilteredPostFeedModels)
        model->setEndOfFeed(endOfFeed);
}

void SearchPostFeedModel::setChronologicalFilteredPostModels(bool chronological)
{
    for (auto& model : mFilteredPostFeedModels)
        model->setChronological(chronological);
}

FilteredSearchPostFeedModel* SearchPostFeedModel::addFilteredPostFeedModel(IPostFilter::Ptr postFilter, int rowSize)
{
    Q_ASSERT(postFilter);
    qDebug() << "Add filtered post feed model:" << postFilter->getName();
    auto model = std::make_unique<FilteredSearchPostFeedModel>(
        std::move(postFilter), this, mUserDid, mContentFilter,
        mMutedWords, mFocusHashtags, mHashtags, mUserSettings, this);

    model->setRowSize(rowSize);
    model->setModelId(mModelId);
    model->setReverseFeed(mReverseFeed);
    model->setChronological(isChronological());
    model->setPosts(mList, mList.size(), mCursor.isEmpty());
    model->setEndOfFeed(isEndOfFeed());
    model->setGetFeedInProgress(isGetFeedInProgress());
    auto* retval = model.get();

    mFilteredPostFeedModels.push_back(std::move(model));
    emit filteredPostFeedModelsChanged();

    return retval;
}

}
