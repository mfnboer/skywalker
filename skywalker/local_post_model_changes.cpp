// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "local_post_model_changes.h"
#include "post.h"

namespace Skywalker {

int LocalPostModelChanges::Change::getReplyCountDelta() const
{
    // Count may be off by 1 when you replied to a post through a notification and the
    // post comes in later into your feed. Not easy to detect though.
    return mReplyCountDelta;
}

int LocalPostModelChanges::Change::getRepostCountDelta(const Post& post) const
{
    if (mRepostCountDelta == 1)
        return post.getRepostUri().isEmpty() ? mRepostCountDelta : 0;

    if (mRepostCountDelta == -1)
        return post.getRepostUri().isEmpty() ? 0 : mRepostCountDelta;

    return mRepostCountDelta;
}

int LocalPostModelChanges::Change::getLikeCountDelta(const Post& post) const
{
    // If you like a post through a notification and it shows up later in a feed
    // *with* the like, then the delta should not be applied

    if (mLikeCountDelta == 1)
        return post.getLikeUri().isEmpty() ? mLikeCountDelta : 0;

    if (mLikeCountDelta == -1)
        return post.getLikeUri().isEmpty() ? 0 : mLikeCountDelta;

    return mLikeCountDelta;
}

int LocalPostModelChanges::Change::getQuoteCountDelta() const
{
    return mQuoteCountDelta;
}

const LocalPostModelChanges::Change* LocalPostModelChanges::getLocalChange(const QString& cid) const
{
    auto it = mChanges.find(cid);
    return it != mChanges.end() ? &it->second : nullptr;
}

const LocalPostModelChanges::Change* LocalPostModelChanges::getLocalUriChange(const QString& uri) const
{
    auto it = mUriChanges.find(uri);
    return it != mUriChanges.end() ? &it->second : nullptr;
}

void LocalPostModelChanges::clearLocalChanges()
{
    mChanges.clear();
    mUriChanges.clear();
}

void LocalPostModelChanges::updatePostIndexedSecondsAgo()
{
    // No real changes, just signal change to refresh
    postIndexedSecondsAgoChanged();
}

void LocalPostModelChanges::updateReplyCountDelta(const QString& cid, int delta)
{
    mChanges[cid].mReplyCountDelta += delta;
    replyCountChanged();
}

void LocalPostModelChanges::updateRepostCountDelta(const QString& cid, int delta)
{
    mChanges[cid].mRepostCountDelta += delta;
    repostCountChanged();
}

void LocalPostModelChanges::updateQuoteCountDelta(const QString& cid, int delta)
{
    mChanges[cid].mQuoteCountDelta += delta;
    quoteCountChanged();
}

void LocalPostModelChanges::updateRepostUri(const QString& cid, const QString& repostUri)
{
    mChanges[cid].mRepostUri = repostUri;
    repostUriChanged();
}

void LocalPostModelChanges::updateLikeCountDelta(const QString& cid, int delta)
{
    mChanges[cid].mLikeCountDelta += delta;
    likeCountChanged();
}

void LocalPostModelChanges::updateLikeUri(const QString& cid, const QString& likeUri)
{
    mChanges[cid].mLikeUri = likeUri;
    likeUriChanged();
}

void LocalPostModelChanges::updateLikeTransient(const QString& cid, bool transient)
{
    mChanges[cid].mLikeTransient = transient;
    likeTransientChanged();
}

void LocalPostModelChanges::updateRepostTransient(const QString& cid, bool transient)
{
    mChanges[cid].mRepostTransient = transient;
    repostTransientChanged();
}

void LocalPostModelChanges::updateThreadgateUri(const QString& cid, const QString& threadgateUri)
{
    mChanges[cid].mThreadgateUri = threadgateUri;
    threadgateUriChanged();
}

void LocalPostModelChanges::updateReplyRestriction(const QString& cid, const QEnums::ReplyRestriction replyRestricion)
{
    mChanges[cid].mReplyRestriction = replyRestricion;
    replyRestrictionChanged();
}

void LocalPostModelChanges::updateReplyRestrictionLists(const QString& cid, const ListViewBasicList replyRestrictionLists)
{
    mChanges[cid].mReplyRestrictionLists = replyRestrictionLists;
    replyRestrictionListsChanged();
}

void LocalPostModelChanges::updateHiddenReplies(const QString& cid, const QStringList& hiddenReplies)
{
    mChanges[cid].mHiddenReplies = hiddenReplies;
    hiddenRepliesChanged();
}

void LocalPostModelChanges::updateThreadMuted(const QString& uri, bool muted)
{
    mUriChanges[uri].mThreadMuted = muted;
    threadMutedChanged();
}

void LocalPostModelChanges::updateBookmarked(const QString& cid, bool bookmarked)
{
    mChanges[cid].mBookmarked = bookmarked;
    bookmarkedChanged();
}

void LocalPostModelChanges::updateBookmarkTransient(const QString& cid, bool transient)
{
    mChanges[cid].mBookmarkTransient = transient;
    bookmarkTransientChanged();
}

void LocalPostModelChanges::updateFeedback(const QString& cid, QEnums::FeedbackType feedback)
{
    mChanges[cid].mFeedback = feedback;
    feedbackChanged();
}

void LocalPostModelChanges::updateFeedbackTransient(const QString& cid, QEnums::FeedbackType transient)
{
    mChanges[cid].mFeedbackTransient = transient;
    feedbackTransientChanged();
}

void LocalPostModelChanges::updateEditedPost(const QString& uri, const QString& cid, const QDateTime& editedAt, const QString& editedCid,
                                             const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost)
{
    if (cid == editedCid)
    {
        qDebug() << "No change:" << cid << "text:" << editedPost->mText;
        return;
    }

    if (mChanges.contains(cid))
    {
        // The post gets a new cid. Move the changes to the new cid.
        mChanges[editedCid] = std::move(mChanges[cid]);
        mChanges.erase(cid);
    }

    editedPostChanged(uri, cid, editedCid, editedAt, editedPost);
}

bool LocalPostModelChanges::updateDetachedRecord(const QString& cid, const QString& postUri)
{
    if (postUri.isEmpty())
    {
        if (!mChanges[cid].mDetachedRecord)
        {
            // Was not locally detached, get record from network
            return true;
        }
        else
        {
            mChanges[cid].mDetachedRecord = nullptr; // re-attach of a previously detached record
        }
    }
    else
    {
        mChanges[cid].mDetachedRecord = RecordView::makeDetachedRecord(postUri);
    }

    detachedRecordChanged();
    return false;
}

void LocalPostModelChanges::updateReAttachedRecord(const QString& cid, RecordView::SharedPtr record)
{
    mChanges[cid].mReAttachedRecord = record;
    reAttachedRecordChanged();
}

void LocalPostModelChanges::updateViewerStatePinned(const QString& cid, bool pinned)
{
    mChanges[cid].mViewerStatePinned = pinned;
    viewerStatePinnedChanged();
}

void LocalPostModelChanges::updatePostDeleted(const QString& cid)
{
    mChanges[cid].mPostDeleted = true;
    postDeletedChanged();
}

}
