// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#include "filtered_search_post_feed_model.h"
#include "search_post_feed_model.h"
#include <ranges>

namespace Skywalker {

FilteredSearchPostFeedModel::FilteredSearchPostFeedModel(IPostFilter::Ptr postFilter,
                                             SearchPostFeedModel* underlyingModel,
                                             const QString& userDid,
                                             const IContentFilter& contentFilter,
                                             const IMatchWords& mutedWords,
                                             const FocusHashtags& focusHashtags,
                                             HashtagIndex& hashtags,
                                             UserSettings* userSettings,
                                             QObject* parent) :
    FilteredPostBaseModel(std::move(postFilter), userDid,
                          contentFilter, mutedWords, focusHashtags, hashtags, userSettings,
                          parent),
    mUnderlyingModel(underlyingModel)
{
}

QVariant FilteredSearchPostFeedModel::getUnderlyingModel()
{
    return QVariant::fromValue(mUnderlyingModel);
}

QString FilteredSearchPostFeedModel::getFeedName() const
{
    if (mUnderlyingModel)
        return QString("%1 [%2]").arg(mUnderlyingModel->getFeedName(), FilteredPostBaseModel::getFeedName());

    return FilteredPostBaseModel::getFeedName();
}


void FilteredSearchPostFeedModel::clear()
{
    if (!mList.empty())
    {
        beginRemoveRowsPhysical(0, mList.size() - 1);
        clearFeed();
        endRemoveRows();
    }

    setNumPostsChecked(0);
    setCheckedTillTimestamp(QDateTime::currentDateTimeUtc());
    qDebug() << "All posts removed";
}

void FilteredSearchPostFeedModel::setPosts(const TimelineFeed& posts, size_t numPosts, bool isLast)
{
    Q_ASSERT(numPosts <= posts.size());
    clear();
    addPosts(posts, numPosts, isLast);
}

void FilteredSearchPostFeedModel::addPosts(const TimelineFeed& posts, size_t numPosts, bool isLast)
{
    Q_ASSERT(numPosts <= posts.size());
    qDebug() << "Add posts:" << getFeedName() << "posts:" << numPosts;
    auto page = createPage(posts, 0, numPosts);

    if (page->mFeed.empty())
        setNumPostsChecked(mNumPostsChecked + numPosts);
    else
        setNumPostsChecked(numPosts - page->mFeed.size());

    addPage(std::move(page), isLast);

    for (const auto& post : posts | std::ranges::views::reverse)
    {
        if (!post.skipChronoCheck())
        {
            setCheckedTillTimestamp(post.getTimelineTimestamp());
            break;
        }
    }
}

void FilteredSearchPostFeedModel::Page::addPost(const Post* post)
{
    mFeed.push_back(post);
}

FilteredSearchPostFeedModel::Page::Ptr FilteredSearchPostFeedModel::createPage(const TimelineFeed& posts, int startIndex, size_t numPosts)
{
    Q_ASSERT(startIndex + numPosts <= posts.size());
    auto page = std::make_unique<Page>();

    for (int i = startIndex; i < startIndex + (int)numPosts; ++i)
    {
        const auto& post = posts[i];

        if (mPostFilter->match(post))
            page->addPost(&post);
    }

    return page;
}

void FilteredSearchPostFeedModel::addPage(Page::Ptr page, bool isLast)
{
    fitToRow(page->mFeed, isLast);

    if (page->mFeed.empty())
    {
        qDebug() << "All posts have been filtered:" << getFeedName();
        return;
    }

    const size_t newRowCount = mList.size() + page->mFeed.size();

    beginInsertRowsPhysical(mList.size(), newRowCount - 1);
    auto posts = page->mFeed | std::views::transform([](const Post* p){ return *p; });
    mList.insert(mList.end(), posts.begin(), posts.end());
    endInsertRows();

    qDebug() << "Added filtered posts:" << page->mFeed.size() << getFeedName() << mList.size();
}

void FilteredSearchPostFeedModel::getFeed(IFeedPager* pager)
{
    if (mUnderlyingModel)
        mUnderlyingModel->getFeed(pager);
    else
        qWarning() << "No underlying model:" << getFeedName();
}

void FilteredSearchPostFeedModel::getFeedNextPage(IFeedPager* pager)
{
    if (mUnderlyingModel)
        mUnderlyingModel->getFeedNextPage(pager);
    else
        qWarning() << "No underlying model:" << getFeedName();
}

}
