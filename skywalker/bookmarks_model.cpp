// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#include "bookmarks_model.h"
#include "list_store.h"

namespace Skywalker {

BookmarksModel::BookmarksModel(const QString& userDid,
                               const ContentFilter& contentFilter,
                               const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                               HashtagIndex& hashtags,
                               UserSettings* userSettings,
                               QObject* parent) :
    AbstractPostFeedModel(userDid, ListStore::NULL_STORE,
                          contentFilter, mutedWords, focusHashtags, hashtags, userSettings,
                          parent)
{
}

void BookmarksModel::clear()
{
    if (!mList.empty())
    {
        beginRemoveRows({}, 0, mList.size() - 1);
        clearFeed();
        endRemoveRows();
    }

    qDebug() << "All bookmarks removed";
}

void BookmarksModel::addBookmarks(const ATProto::AppBskyBookmark::GetBookmarksOutput& output)
{
    qDebug() << "Add bookmarks:" << output.mBookmarks.size() << "cursor:" << output.mCursor.value_or("");

    if (isGetFeedInProgress())
    {
        qWarning() << "Feed already in progress";
        return;
    }

    mCursor = output.mCursor.value_or("");

    // HACK: Bluesky never returns an empty cursor
    if (output.mBookmarks.empty())
        mCursor = "";

    if (mCursor.isEmpty())
        setEndOfFeed(true);

    mPostHydrator.clear();

    for (const auto& bookmark : output.mBookmarks)
        std::visit([this, subject=bookmark->mSubject](auto&& post){ addPost(post, subject); }, bookmark->mItem);

    setGetFeedInProgress(true);
    mPostHydrator.hydratePosts([this, presence=getPresence()](auto posts){
        if (!presence)
            return;

        setGetFeedInProgress(false);
        addHydratedBookmarks(std::move(posts));
    });
}

void BookmarksModel::addHydratedBookmarks(std::vector<Post> posts)
{
    qDebug() << "Add hydrated posts:" << posts.size();
    const size_t newRowCount = mList.size() + posts.size();

    beginInsertRows({}, mList.size(), newRowCount - 1);
    mList.insert(mList.end(), posts.begin(), posts.end());
    endInsertRows();

    qDebug() << "New bookmarks count:" << mList.size();

    if (isEndOfFeed() && !mList.empty())
    {
        mList.back().setEndOfFeed(true);
        const auto index = createIndex(mList.size() - 1, 0);
        emit dataChanged(index, index, { int(Role::EndOfFeed) });
    }
}

void BookmarksModel::addPost(const ATProto::AppBskyFeed::PostView::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr&)
{
    mPostHydrator.addPost(Post(post));
}

void BookmarksModel::addPost(const ATProto::AppBskyFeed::NotFoundPost::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr& subject)
{
    Post p = Post::createNotFound(post->mUri, subject->mCid);
    p.setBookmarked(true);
    mPostHydrator.addPost(p);
}

void BookmarksModel::addPost(const ATProto::AppBskyFeed::BlockedPost::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr& subject)
{
    Post p = Post::createBlocked(post->mUri, subject->mCid);
    p.setBookmarked(true);
    mPostHydrator.addPost(p);
}

}
