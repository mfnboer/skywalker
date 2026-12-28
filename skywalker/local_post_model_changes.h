// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "enums.h"
#include "list_view_include.h"
#include "record_view.h"
#include <atproto/lib/lexicon/app_bsky_feed.h>
#include <QHashFunctions>
#include <QString>
#include <optional>
#include <unordered_map>

namespace Skywalker {

class Post;

class  LocalPostModelChanges
{
public:
    struct Change
    {
        int getReplyCountDelta() const;
        int getRepostCountDelta(const Post& post) const;
        int getLikeCountDelta(const Post& post) const;
        int getQuoteCountDelta() const;

        int mLikeCountDelta = 0;

        // Not-set means not changed.
        // Empty means like removed.
        std::optional<QString> mLikeUri;
        bool mLikeTransient = false;
        bool mRepostTransient = false;

        int mReplyCountDelta = 0;
        int mRepostCountDelta = 0;
        int mQuoteCountDelta = 0;
        std::optional<QString> mRepostUri;
        std::optional<QString> mThreadgateUri;
        QEnums::ReplyRestriction mReplyRestriction = QEnums::REPLY_RESTRICTION_UNKNOWN;
        std::optional<ListViewBasicList> mReplyRestrictionLists;
        std::optional<QStringList> mHiddenReplies;
        std::optional<bool> mThreadMuted;
        std::optional<bool> mBookmarked;
        bool mBookmarkTransient = false;
        RecordView::SharedPtr mDetachedRecord;
        RecordView::SharedPtr mReAttachedRecord;
        std::optional<bool> mViewerStatePinned;
        QEnums::FeedbackType mFeedback = QEnums::FEEDBACK_NONE;
        QEnums::FeedbackType  mFeedbackTransient = QEnums::FEEDBACK_NONE;

        bool mPostDeleted = false;
    };

    LocalPostModelChanges() = default;
    virtual ~LocalPostModelChanges() = default;

    const Change* getLocalChange(const QString& cid) const;
    const Change* getLocalUriChange(const QString& uri) const;
    void clearLocalChanges();

    void updatePostIndexedSecondsAgo();
    void updateReplyCountDelta(const QString& cid, int delta);
    void updateRepostCountDelta(const QString& cid, int delta);
    void updateQuoteCountDelta(const QString& cid, int delta);
    void updateRepostUri(const QString& cid, const QString& repostUri);
    void updateLikeCountDelta(const QString& cid, int delta);
    void updateLikeUri(const QString& cid, const QString& likeUri);
    void updateLikeTransient(const QString& cid, bool transient);
    void updateRepostTransient(const QString& cid, bool transient);
    void updateThreadgateUri(const QString& cid, const QString& threadgateUri);
    void updateReplyRestriction(const QString& cid, const QEnums::ReplyRestriction replyRestricion);
    void updateReplyRestrictionLists(const QString& cid, const ListViewBasicList replyRestrictionLists);
    void updateHiddenReplies(const QString& cid, const QStringList& hiddenReplies);
    void updateThreadMuted(const QString& uri, bool muted);
    void updateBookmarked(const QString& cid, bool bookmarked);
    void updateBookmarkTransient(const QString& cid, bool transient);
    void updateFeedback(const QString& cid, QEnums::FeedbackType feedback);
    void updateFeedbackTransient(const QString& cid, QEnums::FeedbackType transient);
    void updateEditedPost(const QString& uri, const QString& cid, const QDateTime& editedAt, const QString& editedCid,
                          const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost);

    /**
     * @brief updateDetachedRecord
     * @param cid cid of the embedding post
     * @param postUri the quote uri to be detached, empty uri means re-attach
     * @return true when a re-attached quote should be loaded
     */
    bool updateDetachedRecord(const QString& cid, const QString& postUri);

    void updateReAttachedRecord(const QString& cid, RecordView::SharedPtr record);
    void updateViewerStatePinned(const QString& cid, bool pinned);
    void updatePostDeleted(const QString& cid);

protected:
    virtual void postIndexedSecondsAgoChanged() = 0;
    virtual void likeCountChanged() = 0;
    virtual void likeUriChanged() = 0;
    virtual void likeTransientChanged() = 0;
    virtual void repostTransientChanged() = 0;
    virtual void replyCountChanged() = 0;
    virtual void repostCountChanged() = 0;
    virtual void quoteCountChanged() = 0;
    virtual void repostUriChanged() = 0;
    virtual void threadgateUriChanged() = 0;
    virtual void replyRestrictionChanged() = 0;
    virtual void replyRestrictionListsChanged() = 0;
    virtual void hiddenRepliesChanged() = 0;
    virtual void threadMutedChanged() = 0;
    virtual void bookmarkedChanged() = 0;
    virtual void bookmarkTransientChanged() = 0;
    virtual void feedbackChanged() = 0;
    virtual void feedbackTransientChanged() = 0;
    virtual void editedPostChanged(const QString& uri, const QString& cid, const QString& editedCid, const QDateTime& editedAt,
                                   const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost) = 0;
    virtual void detachedRecordChanged() = 0;
    virtual void reAttachedRecordChanged() = 0;
    virtual void viewerStatePinnedChanged() = 0;
    virtual void postDeletedChanged() = 0;

private:
    // Mapping from post CID to change
    std::unordered_map<QString, Change> mChanges;

    // Mapping from post URI to change
    std::unordered_map<QString, Change> mUriChanges;
};

}
