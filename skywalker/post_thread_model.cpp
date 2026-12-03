// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "post_thread_model.h"
#include "author_cache.h"
#include "list_store.h"
#include "thread_unroller.h"

namespace Skywalker {

PostThreadModel::PostThreadModel(const QString& threadEntryUri, QEnums::PostThreadType postThreadType,
                                 QEnums::ReplyOrder replyOrder,
                                 bool threadFirst,
                                 const QString& userDid,
                                 const ContentFilter& contentFilter,
                                 const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                                 HashtagIndex& hashtags,
                                 UserSettings* userSettings,
                                 QObject* parent) :
    AbstractPostFeedModel(userDid, ListStore::NULL_STORE,
                          contentFilter, mutedWords, focusHashtags, hashtags, userSettings,
                          parent),
    mThreadEntryUri(threadEntryUri),
    mUnrollThread(postThreadType == QEnums::POST_THREAD_UNROLLED),
    mOnlyEntryAuthorPosts(postThreadType == QEnums::POST_THREAD_UNROLLED || postThreadType == QEnums::POST_THREAD_ENTRY_AUTHOR_POSTS),
    mPostThreadType(postThreadType),
    mReplyOrder(replyOrder),
    mThreadFirst(threadFirst)
{}

void PostThreadModel::setReplyOrder(QEnums::ReplyOrder replyOrder)
{
    qDebug() << "Set reply order:" << replyOrder;

    if (mReplyOrder == replyOrder)
        return;

    mReplyOrder = replyOrder;

    if (mRawPostThread)
        setPostThread(mRawPostThread, {}, false);
}

 QEnums::ReplyOrder PostThreadModel::getReplyOrder()
 {
     return mReplyOrder;
 }

 bool PostThreadModel::getReplyOrderThreadFirst()
 {
     return mThreadFirst;
 }

 void PostThreadModel::setReplyOrderThreadFirst(bool threadFirst)
 {
     if (mThreadFirst == threadFirst)
         return;

     mThreadFirst = threadFirst;

     if (mRawPostThread)
         setPostThread(mRawPostThread, {}, false);
 }

void PostThreadModel::insertPage(const TimelineFeed::iterator& feedInsertIt, const Page& page, int pageSize)
{
    mList.insert(feedInsertIt, page.mFeed.begin(), page.mFeed.begin() + pageSize);
}

void PostThreadModel::setPostThread(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread,
                                    const PostThreadSetCb& postThreadSetCb, bool hydrate)
{
    mRawPostThread = thread;

    if (!mList.empty())
        clear();

    setThreadgateView(thread->mThreadgate);

    createPage(thread, false, [this, presence=getPresence(), postThreadSetCb](auto page){
        if (page->mFeed.empty())
        {
            qWarning() << "Page has no posts";

            if (postThreadSetCb)
                postThreadSetCb(-1);

            return;
        }

        const size_t newRowCount = page->mFirstHiddenReplyIndex == -1 ? page->mFeed.size() : page->mFirstHiddenReplyIndex + 1;
        const size_t pageInsertCount = page->mFirstHiddenReplyIndex == -1 ? page->mFeed.size() : page->mFirstHiddenReplyIndex;

        beginInsertRows({}, 0, newRowCount - 1);
        insertPage(mList.end(), *page, pageInsertCount);
        setThreadPostCounters();

        if (page->mFirstHiddenReplyIndex != -1)
            mList.push_back(Post::createHiddenPosts());

        if (!mList.empty())
            mList.back().setEndOfFeed(true);

        endInsertRows();

        if (page->mFirstHiddenReplyIndex != -1)
            mHiddenRepliesFeed.assign(page->mFeed.begin() + page->mFirstHiddenReplyIndex, page->mFeed.end());

        qDebug() << "New feed size:" << mList.size();

        if (postThreadSetCb)
            postThreadSetCb(page->mEntryPostIndex);
    }, hydrate);
}

void PostThreadModel::addMorePosts(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, const AddedMoreCb& addedCb)
{
    if (mList.empty())
    {
        qWarning() << "Cannot add more posts to an empty thread";

        if (addedCb)
            addedCb(false);

        return;
    }

    setThreadgateView(thread->mThreadgate);

    createPage(thread, true, [this, presence=getPresence(), addedCb](auto page){
        if (page->mFeed.size() <= 1)
        {
            qWarning() << "Page has no new posts:" << page->mFeed.size();

            if (addedCb)
                addedCb(false);

            return;
        }

        const auto& post = page->mFeed.front();
        const int index = findPost(post.getCid());

        if (index == -1)
        {
            qWarning() << "Post not found, cid:" << post.getCid();

            if (addedCb)
                addedCb(false);

            return;
        }

        // NOTE: the first post must not be inserted as it is the same as the leaf post to
        // which we add.
        const size_t pageInsertCount = (page->mFirstHiddenReplyIndex == -1 ? page->mFeed.size() : page->mFirstHiddenReplyIndex) - 1;

        if (pageInsertCount > 0)
        {
            beginInsertRows({}, index + 1, index + pageInsertCount);
            auto feedInsertIt = mList.begin() + index + 1;
            mList.insert(feedInsertIt, page->mFeed.begin() + 1, page->mFeed.begin() + 1 + pageInsertCount);
            endInsertRows();
        }

        if (page->mFirstHiddenReplyIndex != -1)
        {
            mHiddenRepliesFeed.insert(mHiddenRepliesFeed.end(), page->mFeed.begin() + page->mFirstHiddenReplyIndex, page->mFeed.end());

            if (!mList.back().isHiddenPosts())
            {
                beginInsertRows({}, mList.size(), mList.size());
                mList.push_back(Post::createHiddenPosts());
                endInsertRows();
            }
        }

        auto& postBeforeInsert = mList[index];
        postBeforeInsert.removeThreadType(QEnums::THREAD_LEAF);
        postBeforeInsert.setEndOfFeed(false);
        mList.back().setEndOfFeed(true);
        setThreadPostCounters();
        changeData({ int(Role::PostThreadPostIndex), int(Role::PostThreadPostCount), int(Role::PostThreadType), int(Role::EndOfFeed) });

        if (addedCb)
            addedCb(true);
    }, true);
}

void PostThreadModel::addOlderPosts(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, const AddedCb& addedCb)
{
    if (mList.empty())
    {
        qWarning() << "Cannot add older posts to an empty thread";

        if (addedCb)
            addedCb();

        return;
    }

    setThreadgateView(thread->mThreadgate);

    createPage(thread, false, [this, presence=getPresence(), addedCb](auto page){
        if (page->mFeed.size() <= 1)
        {
            qWarning() << "Page has no new posts:" << page->mFeed.size();

            if (addedCb)
                addedCb();

            return;
        }

        const auto& leafPost = page->mFeed.back();

        if (leafPost.getUri() != getRootUri())
        {
            qWarning() << "Root post mismatch:" << getRootUri() << "leaf:" << leafPost.getUri();

            if (addedCb)
                addedCb();

            return;
        }

        // The leaf node must not be inserted as it is the same as the current root
        const size_t pageInsertCount = page->mFeed.size() - 1;
        Q_ASSERT(pageInsertCount > 0);
        mList.front().removeThreadType(QEnums::THREAD_TOP);

        beginInsertRows({}, 0, pageInsertCount - 1);
        mList.insert(mList.begin(), page->mFeed.begin(), page->mFeed.begin() + pageInsertCount);
        endInsertRows();

        mList.front().addThreadType(QEnums::THREAD_TOP);
        setThreadPostCounters();
        changeData({ int(Role::PostThreadPostIndex), int(Role::PostThreadPostCount), int(Role::PostThreadType) });

        if (addedCb)
            addedCb();
    }, true);
}

QString PostThreadModel::getRootUri() const
{
    return !mList.empty() ? mList.front().getUri() : QString{};
}

QString PostThreadModel::getPostToAttachMore() const
{
    if (mList.empty())
        return {};

    const auto& firstPost = mList.front();
    const auto authorDid = firstPost.getAuthorDid();

    for (const auto& post : mList)
    {
        if (post.getThreadType() & QEnums::THREAD_LEAF)
        {
            if (post.getReplyCount() == 0)
                return {};

            if (post.getAuthorDid() == authorDid)
                return post.getUri();

            return {};
        }

        if (post.getAuthorDid() != authorDid)
            break;
    }

    return {};
}

void PostThreadModel::showHiddenReplies()
{
    qDebug() << "Show hidden replies:" << mHiddenRepliesFeed.size();

    if (mHiddenRepliesFeed.empty())
    {
        qDebug() << "No hidden replies";
        return;
    }

    // Remove hidden replies place holder
    beginRemoveRows({}, mList.size() - 1, mList.size() - 1);
    mList.erase(mList.begin() + mList.size() - 1);
    endRemoveRows();

    const size_t newRowCount = mList.size() + mHiddenRepliesFeed.size();

    beginInsertRows({}, mList.size(), newRowCount - 1);
    mList.insert(mList.end(), mHiddenRepliesFeed.begin(), mHiddenRepliesFeed.end());
    mList.back().setEndOfFeed(true);
    endInsertRows();

    mHiddenRepliesFeed.clear();
    qDebug() << "New feed size:" << mList.size();
}

void PostThreadModel::unrollThread()
{
    qDebug() << "Unroll thread, feed size:" << mList.size();

    if (mList.empty())
        return;

    if (!mUnrollThread)
        return;

    mFirstPostFromUnrolledThread = mList.front();
    const auto unrolledFeed = ThreadUnroller::unrollThread(mList);
    qDebug() << "Unrolled feeds szie:" << unrolledFeed.size();

    beginRemoveRows({}, 0, mList.size() - 1);
    mList.clear();
    endRemoveRows();

    beginInsertRows({}, 0, unrolledFeed.size() - 1);
    mList = unrolledFeed;
    endInsertRows();
}

QString PostThreadModel::getFirstUnrolledPostText() const
{
    if (!mFirstPostFromUnrolledThread)
        return "";

    return mFirstPostFromUnrolledThread->getFormattedText();
}

QString PostThreadModel::getFirstUnrolledPostPlainText() const
{
    if (!mFirstPostFromUnrolledThread)
        return "";

    return mFirstPostFromUnrolledThread->getText();
}

QString PostThreadModel::getFullThreadPlainText() const
{
    if (mList.empty())
        return "";

    QString text = mList.front().getText();

    for (int i = 1; i < (int)mList.size(); ++i)
    {
        const Post& post = mList[i];
        text += '\n';
        text += post.getText();
    }

    return text;
}

QEnums::ReplyRestriction PostThreadModel::getReplyRestriction() const
{
    if (mList.empty())
        return QEnums::REPLY_RESTRICTION_NONE;

    const auto& post = mList[0];
    const auto* change = LocalPostModelChanges::getLocalChange(post.getCid());
    const auto restriction = change && change->mReplyRestriction != QEnums::REPLY_RESTRICTION_UNKNOWN ? change->mReplyRestriction : post.getReplyRestriction();

    if (post.isReplyDisabled() && restriction == QEnums::REPLY_RESTRICTION_NONE)
        return QEnums::REPLY_RESTRICTION_UNKNOWN;

    return restriction;
}

BasicProfile PostThreadModel::getReplyRestrictionAuthor() const
{
    if (mList.empty())
        return {};

    const auto& post = mList[0];
    const auto* change = LocalPostModelChanges::getLocalChange(post.getCid());
    const auto restriction = change && change->mReplyRestriction != QEnums::REPLY_RESTRICTION_UNKNOWN ? change->mReplyRestriction : post.getReplyRestriction();

    if (restriction == QEnums::REPLY_RESTRICTION_NONE)
        return {};

    return post.getAuthor();
}

ListViewBasicList PostThreadModel::getReplyRestrictionLists() const
{
    if (mList.empty())
        return {};

    const auto& post = mList[0];
    const auto* change = LocalPostModelChanges::getLocalChange(post.getCid());
    return change && change->mReplyRestrictionLists ? *change->mReplyRestrictionLists : post.getReplyRestrictionLists();
}

void PostThreadModel::clear()
{
    if (!mList.empty())
    {
        beginRemoveRows({}, 0, mList.size() - 1);
        clearFeed();
        endRemoveRows();
    }

    setThreadgateView(nullptr);
    mHiddenRepliesFeed.clear();
    qDebug() << "All posts removed";
}

static void cacheAuthor(const Post& post)
{
    const auto* postView = post.getPostView();
    if (postView)
    {
        const auto& author = postView->mAuthor;
        if (author)
        {
            const BasicProfile authorProfile(author);
            AuthorCache::instance().put(authorProfile);
        }
    }
}

void PostThreadModel::Page::setPosts(std::vector<Post> posts)
{
    mFeed.clear();

    for (auto& post : posts)
        mFeed.emplace_back(std::move(post));
}

Post& PostThreadModel::Page::addPost(const Post& post)
{
    mPostFeedModel.preprocess(post);
    mFeed.push_back(post);
    mFeed.back().setPostType(QEnums::POST_THREAD);
    cacheAuthor(post);
    return mFeed.back();
}

Post& PostThreadModel::Page::prependPost(const Post& post)
{
    mPostFeedModel.preprocess(post);
    mFeed.push_front(post);
    mFeed.front().setPostType(QEnums::POST_THREAD);
    cacheAuthor(post);
    return mFeed.front();
}

void PostThreadModel::Page::addReplyThread(const ATProto::AppBskyFeed::ThreadElementType& reply,
                                           bool directReply, bool firstDirectReply, int indentLevel)
{
    auto threadPost = Post::createPost(reply, mPostFeedModel.mThreadgateView);

    // We don't want to display a blocked post place holder.
    if (threadPost.isBlocked())
        return;

    threadPost.addThreadType(QEnums::THREAD_CHILD);
    threadPost.setThreadIndentLevel(indentLevel);

    if (directReply)
    {
        threadPost.addThreadType(QEnums::THREAD_DIRECT_CHILD);

        if (firstDirectReply)
            threadPost.addThreadType(QEnums::THREAD_FIRST_DIRECT_CHILD);
    }
    else
    {
        threadPost.setParentInThread(true);
    }

    addPost(threadPost);

    if (!threadPost.isPlaceHolder() && ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(reply))
    {
        const auto& post(std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(reply));
        if (!post->mReplies.empty())
        {
            mPostFeedModel.sortReplies(post.get());
            const auto& nextReply = post->mReplies[0];

            // Hide a reply that is not a direct reply of the thread entry post.
            // The user will see the current post as a post with a non-zero reply count.
            // By clicking on this post the hidden replies can be accessed.
            if (!mPostFeedModel.isHiddenReply(nextReply))
            {
                if (mPostFeedModel.mOnlyEntryAuthorPosts)
                {
                    auto nextReplyPost = Post::createPost(nextReply, mPostFeedModel.mThreadgateView);

                    if (nextReplyPost.getAuthorDid() == threadPost.getAuthorDid())
                        addReplyThread(nextReply, false, false, indentLevel);
                }
                else
                {
                    addReplyThread(nextReply, false, false, indentLevel);
                }
            }
            else
            {
                mFeed.back().addThreadType(QEnums::THREAD_LEAF);
            }
        }
        else
        {
            mFeed.back().addThreadType(QEnums::THREAD_LEAF);
        }
    }
    else
    {
        mFeed.back().addThreadType(QEnums::THREAD_LEAF);
    }
}

void PostThreadModel::setThreadgateView(const ATProto::AppBskyFeed::ThreadgateView::SharedPtr& threadgateView)
{
    mThreadgateView = threadgateView;
}

bool PostThreadModel::isHiddenReply(const QString& uri) const
{
    if (!mThreadgateView || !mThreadgateView->mRecord)
        return false;

    return mThreadgateView->mRecord->mHiddenReplies.contains(uri);
}

bool PostThreadModel::isHiddenReply(const ATProto::AppBskyFeed::ThreadElementType& reply) const
{
    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(reply))
        return false;

    const auto post = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(reply);
    Q_ASSERT(post);
    return isHiddenReply(post->mPost->mUri);
}

// Pin posts are used to fill the bookmark feed. They are annoying in the thread.
bool PostThreadModel::isPinPost(const ATProto::AppBskyFeed::PostView& post) const
{
    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(post.mRecord))
        return false;

    const auto postRecord = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(post.mRecord).get();
    Q_ASSERT(postRecord);
    return postRecord->mText == "📌";
}

void PostThreadModel::sortReplies(ATProto::AppBskyFeed::ThreadViewPost* viewPost) const
{
    std::sort(viewPost->mReplies.begin(), viewPost->mReplies.end(),
        [this, viewPost](const ATProto::AppBskyFeed::ThreadElementType& lhs, const ATProto::AppBskyFeed::ThreadElementType& rhs) {
            // ThreadViewPost before others
            if (lhs.index() != rhs.index())
            {
                if (ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(lhs))
                    return true;

                if (ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(rhs))
                    return false;

                return lhs.index() < rhs.index();
            }

            if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(lhs))
                return lhs < rhs; // no order here, just pick pointer order

            Q_ASSERT(ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(lhs));
            Q_ASSERT(ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(rhs));

            const auto& lhsPost = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(lhs)->mPost;
            const auto& rhsPost = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(rhs)->mPost;

            // Non-hidden before hidden
            const bool lhsHidden = isHiddenReply(lhsPost->mUri);
            const bool rhsHidden = isHiddenReply(rhsPost->mUri);

            if (lhsHidden != rhsHidden)
                return lhsHidden < rhsHidden;

            // Non-pin before pin
            const bool lhsPin = isPinPost(*lhsPost);
            const bool rhsPin = isPinPost(*rhsPost);

            if (lhsPin != rhsPin)
                return lhsPin < rhsPin;

            // When we unroll a thread we filter out all posts from the same author.
            // If the author made multiple replies on a post, then we want the oldest,
            // assuming that the thread was posted in one go, the oldest is most likely
            // the thread continuation.
            const auto& lhsAuthor = lhsPost->mAuthor;
            const auto& rhsAuthor = rhsPost->mAuthor;

            // When sorting the thread first, keep the replies from the author first as
            // those are most likely forming a thread.
            if (mThreadFirst || mReplyOrder == QEnums::REPLY_ORDER_SMART || mUnrollThread)
            {
                if (lhsAuthor->mDid != rhsAuthor->mDid)
                {
                    // Author before others
                    if (lhsAuthor->mDid == viewPost->mPost->mAuthor->mDid)
                        return true;

                    if (rhsAuthor->mDid == viewPost->mPost->mAuthor->mDid)
                        return false;
                }
                else if (lhsAuthor->mDid == viewPost->mPost->mAuthor->mDid)
                {
                    // The oldest reply from the author is most likely the thread continuation
                    return olderLessThan(viewPost, *lhsPost, *rhsPost);
                }
            }

            switch (mReplyOrder)
            {
            case QEnums::REPLY_ORDER_SMART:
                return smartLessThan(viewPost, *lhsPost, *rhsPost);
            case QEnums::REPLY_ORDER_OLDEST_FIRST:
                return olderLessThan(viewPost, *lhsPost, *rhsPost);
            case QEnums::REPLY_ORDER_NEWEST_FIRST:
                return newerLessThan(viewPost, *lhsPost, *rhsPost);
            case QEnums::REPLY_ORDER_POPULARITY:
                return mostPopularLessThan(viewPost, *lhsPost, *rhsPost);
            case QEnums::REPLY_ORDER_ENGAGEMENT:
                return engagementLessThan(viewPost, *lhsPost, *rhsPost);
            }

            qWarning() << "Unknown reply order:" << mReplyOrder;
            return smartLessThan(viewPost, *lhsPost, *rhsPost);
        });
}

// Sort replies in this order:
// 1. Reply from author (already done above for all orders)
// 2. Your replies, new before old.
// 3. Replies from following, new before old.
// 4. Replies from other, by popular
// 5. Hidden replies (previous steps only for non-hidden replies), new before old.
bool PostThreadModel::smartLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                                    const ATProto::AppBskyFeed::PostView& lhsReply,
                                    const ATProto::AppBskyFeed::PostView& rhsReply) const
{
    const auto& lhsAuthor = lhsReply.mAuthor;
    const auto& rhsAuthor = rhsReply.mAuthor;

    if (lhsAuthor->mDid != rhsAuthor->mDid)
    {
        // User before others
        if (lhsAuthor->mDid == mUserDid)
            return true;

        if (rhsAuthor->mDid == mUserDid)
            return false;

        const bool lhsFollowing = lhsAuthor->mViewer && lhsAuthor->mViewer->mFollowing && !lhsAuthor->mViewer->mFollowing->isEmpty();
        const bool rhsFollowing = rhsAuthor->mViewer && rhsAuthor->mViewer->mFollowing && !rhsAuthor->mViewer->mFollowing->isEmpty();

        // Following before non-following
        if (lhsFollowing != rhsFollowing)
            return lhsFollowing;
    }

    // finally by popular
    return mostPopularLessThan(viewPost, lhsReply, rhsReply);
}

bool PostThreadModel::newerLessThan(ATProto::AppBskyFeed::ThreadViewPost*,
                                    const ATProto::AppBskyFeed::PostView& lhsReply,
                                    const ATProto::AppBskyFeed::PostView& rhsReply) const
{
    // New before old
    return lhsReply.mIndexedAt > rhsReply.mIndexedAt;
}

bool PostThreadModel::olderLessThan(ATProto::AppBskyFeed::ThreadViewPost*,
                                    const ATProto::AppBskyFeed::PostView& lhsReply,
                                    const ATProto::AppBskyFeed::PostView& rhsReply) const
{
    return lhsReply.mIndexedAt < rhsReply.mIndexedAt;
}

static int calcPopularity(const ATProto::AppBskyFeed::PostView& post)
{
    return post.mLikeCount + post.mRepostCount;
}

bool PostThreadModel::mostPopularLessThan(ATProto::AppBskyFeed::ThreadViewPost*,
                                          const ATProto::AppBskyFeed::PostView& lhsReply,
                                          const ATProto::AppBskyFeed::PostView& rhsReply) const
{
    const int lhsPopularity = calcPopularity(lhsReply);
    const int rhsPopularity = calcPopularity(rhsReply);

    if (lhsPopularity != rhsPopularity)
        return lhsPopularity > rhsPopularity;

    // New before old
    return lhsReply.mIndexedAt > rhsReply.mIndexedAt;
}

static int calcEngagement(const ATProto::AppBskyFeed::PostView& post)
{
    return post.mReplyCount + post.mQuoteCount;
}

bool PostThreadModel::engagementLessThan(ATProto::AppBskyFeed::ThreadViewPost*,
                                         const ATProto::AppBskyFeed::PostView& lhsReply,
                                         const ATProto::AppBskyFeed::PostView& rhsReply) const
{
    const int lhsEngagement = calcEngagement(lhsReply);
    const int rhsEngagement = calcEngagement(rhsReply);

    if (lhsEngagement != rhsEngagement)
        return lhsEngagement > rhsEngagement;

    // New before old
    return lhsReply.mIndexedAt > rhsReply.mIndexedAt;
}

void PostThreadModel::createPage(
    const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, bool addMore,
    const PageCreatedCb& pageCreatedCb, bool hydrate)
{
    auto page = std::make_shared<Page>(*this);
    page->mRawThread = thread;

    ATProto::AppBskyFeed::ThreadViewPost* viewPost = nullptr;
    const auto& postThread = page->mRawThread->mThread;
    Post post = Post::createPost(postThread, mThreadgateView);
    post.addThreadType(QEnums::THREAD_ENTRY);
    const auto postEntryDid = post.getAuthorDid();

    if (!post.isPlaceHolder() && ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(postThread))
    {
        viewPost = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(postThread).get();

        if (!viewPost->mParent)
            post.addThreadType(QEnums::THREAD_TOP);
        else
            post.setParentInThread(true);

        if (viewPost->mReplies.empty())
            post.addThreadType(QEnums::THREAD_LEAF);
    }
    else
    {
        post.addThreadType(QEnums::THREAD_TOP);
        post.addThreadType(QEnums::THREAD_LEAF);
    }

    if (!post.isBlocked())
        page->addPost(post);

    if (viewPost)
    {
        auto parent = viewPost->mParent;

        // If more posts are added to the threads, then parent posts are in the thread model
        // already.
        while (parent && !addMore)
        {
            Post parentPost = Post::createPost(*parent, mThreadgateView);

            if (mOnlyEntryAuthorPosts && parentPost.getAuthorDid() != postEntryDid)
                break;

            parentPost.addThreadType(QEnums::THREAD_PARENT);

            if (!parentPost.isPlaceHolder() && ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(*parent))
            {
                const auto threadPost = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(*parent);
                parent = threadPost->mParent;

                if (!parent)
                    parentPost.addThreadType(QEnums::THREAD_TOP);
                else
                    parentPost.setParentInThread(true);
            }
            else
            {
                parentPost.addThreadType(QEnums::THREAD_TOP);
                parent = std::nullopt;
            }

            if (!parentPost.isBlocked())
                page->prependPost(parentPost);
        }

        // The entry post is now at the end of the feed
        page->mEntryPostIndex = page->mFeed.size() - 1;

        bool firstReply = !addMore;
        const bool directReply = !addMore;
        sortReplies(viewPost);
        const int indentLevel = viewPost->mReplies.size() > 1 ? 1 : 0;

        for (const auto& reply : viewPost->mReplies)
        {
            if (mOnlyEntryAuthorPosts)
            {
                Post replyPost = Post::createPost(reply, mThreadgateView);

                if (replyPost.getAuthorDid() != postEntryDid)
                    continue;
            }

            if (page->mFirstHiddenReplyIndex == -1 && isHiddenReply(reply))
            {
                page->mFirstHiddenReplyIndex = page->mFeed.size();
                qDebug() << "First hidden reply:" << page->mFirstHiddenReplyIndex;
            }

            page->addReplyThread(reply, directReply, firstReply, indentLevel);
            firstReply = false;

            // We only need the first reply in a thread if there are multiple by
            // the same author. The other replies are most likely comments on the
            // thread that have been added later.
            if (mOnlyEntryAuthorPosts)
                break;
        }
    }

    if (hydrate)
    {
        hydratePage(page, pageCreatedCb);
        return;
    }

    if (pageCreatedCb)
        pageCreatedCb(page);
}

void PostThreadModel::hydratePage(Page::SharedPtr page, const PageCreatedCb& pageCreatedCb)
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

QVariant PostThreadModel::getData(int row, AbstractPostFeedModel::Role role)
{
    auto index = createIndex(row, 0);
    return data(index, (int)role);
}

void PostThreadModel::replyRestrictionChanged()
{
    AbstractPostFeedModel::replyRestrictionChanged();
    emit threadReplyRestrictionChanged();
}

void PostThreadModel::replyRestrictionListsChanged()
{
    AbstractPostFeedModel::replyRestrictionListsChanged();
    emit threadReplyRestrictionListsChanged();
}

void PostThreadModel::setThreadPostCounters()
{
    if (mList.size() < 2)
        return;

    bool inThread = (mList[0].getAuthorDid() == mList[1].getAuthorDid());
    const QString threadAuthorDid = mList[0].getAuthorDid();
    int count = 0;

    for (auto& post : mList)
    {
        if (inThread)
        {
            if (post.getAuthorDid() == threadAuthorDid)
                post.setThreadPostIndex(++count);
            else
                inThread = false;
        }

        if (!inThread)
        {
            post.setThreadPostCount(0);
            post.setThreadPostIndex(0);
        }
    }

    for (int i = 0; i < count; ++i)
    {
        auto& post = mList[i];
        post.setThreadPostCount(count);
    }
}

}
