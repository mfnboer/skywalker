// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "enums.h"
#include "external_view.h"
#include "image_view.h"
#include "language_utils.h"
#include "normalized_word_index.h"
#include "profile.h"
#include "record_view.h"
#include "record_with_media_view.h"
#include "text_meta_info.h"
#include "video_view.h"
#include "named_link.h"
#include <atproto/lib/lexicon/app_bsky_feed.h>
#include <atproto/lib/lexicon/rsvp_atmo.h>

namespace Skywalker {

struct PostReplyRef;

class Post : public NormalizedWordIndex
{
public:
    using Ptr = std::unique_ptr<Post>;

    // A gap place holder is created to represent a gap in the timeline, i.e.
    // missing posts that have not been retrieved. The gapCursor can be use
    // to fetch those posts.
    static Post createGapPlaceHolder(const QString& gapCursor);
    static Post createHiddenPosts();
    static Post createNotFound(const QString uri = "", const QString cid = "");
    static Post createBlocked(const QString uri = "", const QString cid = "", const BlockedAuthor blockedAuthor = {});
    static Post createNotSupported(const QString& unsupportedType);
    static Post createEndOfFeedPlaceHolder();
    static Post createPost(const ATProto::AppBskyFeed::ThreadElementType& threadElement, const ATProto::AppBskyFeed::ThreadgateView::SharedPtr& threadgateView);
    static Post createPost(const ATProto::AppBskyFeed::ReplyRef::ReplyElementType& replyElement);
    static Post fromJson(const QJsonObject& json);
    static void initNextGapId(int gapId) { sNextGapId = gapId; }

    explicit Post(const ATProto::AppBskyFeed::FeedViewPost::SharedPtr feedViewPost = nullptr);
    explicit Post(const ATProto::AppBskyFeed::PostView::SharedPtr postView);

    ATProto::AppBskyFeed::FeedViewPost::SharedPtr getFeedViewPost() const { return mFeedViewPost; }
    const ATProto::AppBskyFeed::PostView* getPostView() const { return mPost.get(); }

    bool isPlaceHolder() const { return !mPost; }
    bool isGap() const { return !mPost && mGapId > 0; }
    bool isEndOfFeed() const { return mEndOfFeed; }
    int getGapId() const { return mGapId; }
    const QString& getGapCursor() const { return mGapCursor; }
    QEnums::PostType getPostType() const { return mPostType; }
    bool isParentInThread() const { return mParentInThread; }

    const QString& getCid() const;
    const QString& getUri() const;

    void setOverrideCid(const QString& cid) { mOverrideCid = cid; }
    void setOverrideUri(const QString& uri) { mOverrideUri = uri; }

    // The indexedAt of a post or repost
    QDateTime getTimelineTimestamp() const;
    QDateTime getRepostTimestamp() const;

    void setReplyRefTimestamp(const QDateTime& timestamp) { mReplyRefTimestamp = timestamp; }
    void setTimelineTimestamp(const QDateTime& timestamp) { mTimelineTimestamp = timestamp; }

    void setOverrideText(const QString& text) { mOverrideText = text; }
    void setOverrideFormattedText(const QString& formattedText) { mOverrideFormattedText = formattedText; }

    QString getText() const override;
    QString getFormattedText(const std::set<QString>& emphasizeHashtags = {}, const QString& linkColor = {}) const;
    TextMetaInfo getTextMetaInfo() const;

    NamedLink::List getDraftEmbeddedLinks() const;

    // NOTE: embedded mentions will have a DID as link.
    NamedLink::List getEmbeddedLinks() const;

    BasicProfile getAuthor() const override;
    QString getAuthorDid() const { return getAuthor().getDid(); }
    QDateTime getIndexedAt() const;
    void setOverrideIndexedAt(QDateTime dateTime) { mOverrideIndexedAt = dateTime; }
    QDateTime getEditedAt() const;
    bool canCorrectEdit() const;
    bool isRepost() const;
    std::optional<BasicProfile> getRepostedBy() const;
    QString getReasonRepostUri() const;
    QString getReasonRepostCid() const;
    bool isReply() const;
    void setOverrideIsReply(bool isReply) { mOverrideIsReply = isReply; }
    std::optional<PostReplyRef> getViewPostReplyRef() const;
    std::optional<BasicProfile> getReplyToAuthor() const;
    ATProto::ComATProtoRepo::StrongRef::SharedPtr getReplyToRef() const;
    QString getReplyToCid() const;
    QString getReplyToUri() const;
    QString getReplyToAuthorDid() const;
    QString getReplyRootAuthorDid() const;
    ATProto::ComATProtoRepo::StrongRef::SharedPtr getReplyRootRef() const;
    QString getReplyRootCid() const;
    QString getReplyRootUri() const;
    QString getFeedContext() const;

    bool hasUnknownEmbed() const;
    QString getUnknownEmbedType() const;
    QList<ImageView> getImages() const override;
    QList<ImageView> getImagesIncludingRecordWithMedia() const;
    bool hasImages(bool includingRecordWithMedia = false) const;
    QList<ImageView> getDraftImages() const;
    VideoView::Ptr getVideoView() const override;
    VideoView::Ptr getVideoViewIncludingRecordWithMedia() const;
    bool hasVideo(bool includingRecordWithMedia = false) const;
    VideoView::Ptr getDraftVideoView() const;
    ExternalView::Ptr getExternalView() const override;
    bool hasExternal() const;
    RecordView::Ptr getRecordView() const;
    RecordWithMediaView::Ptr getRecordWithMediaView() const;
    RecordView::SharedPtr getRecordViewFromRecordOrRecordWithMedia() const;
    bool isQuotePost() const;

    void setEditedAltTexts(const std::vector<bool>& edited) { mEditedAltTexts = edited; }

    int getReplyCount() const;
    void setOverrideReplyCount(int count) { mOverrideReplyCount = count; }
    int getRepostCount() const;
    void setOverrideRepostCount(int count) { mOverrideRepostCount = count; }
    int getLikeCount() const;
    void setOverrideLikeCount(int count) { mOverrideLikeCount = count; }
    int getQuoteCount() const;
    void setOverrideQuoteCount(int count) { mOverrideQuoteCount = count; }
    QString getRepostUri() const;
    void setOverrideRepostUri(const QString& uri) { mOverrideRepostUri = uri; }
    QString getLikeUri() const;
    void setOverrideLikeUri(const QString& uri) { mOverrideLikeUri = uri; }
    void setBookmarked(bool bookmarked) { mIsBookmarked = bookmarked; }
    bool isBookmarked() const;
    void setOverrideBookmarked(bool bookmarked) { mOverrideIsBookmarked = bookmarked; }
    bool isThreadMuted() const;
    void setOverrideThreadMuted(bool muted) { mOverrideThreadMuted = muted; }
    bool isReplyDisabled() const;
    void setOverrideReplyDisabled(bool disabled) { mOverrideReplyDisabled = disabled; }
    bool isEmbeddingDisabled() const;
    void setOverrideEmbeddingDisabled(bool disabled) { mOverrideEmbeddingDisabled = disabled; }
    bool isViewerStatePinned() const;

    ATProto::AppBskyFeed::ThreadgateView::SharedPtr getThreadgateView() const;
    void setThreadgateView(const ATProto::AppBskyFeed::ThreadgateView::SharedPtr& threadgate) { mThreadgateView = threadgate; }
    QString getThreadgateUri() const;
    static QEnums::ReplyRestriction makeReplyRestriction(bool allowMention, bool allowFollower, bool allowFollowing, bool allowList, bool allowNobody);
    QEnums::ReplyRestriction getReplyRestriction() const;
    ListViewBasicList getReplyRestrictionLists() const;
    QStringList getHiddenReplies() const;
    bool isHiddenReply() const;

    void setEndOfFeed(bool end) { mEndOfFeed = end; }
    void setPostType(QEnums::PostType postType) { mPostType = postType; }
    void setParentInThread(bool parentInThread) { mParentInThread = parentInThread; }
    void setReplyToAuthor(const BasicProfile& profile) { mReplyToAuthor = profile; }

    QEnums::FoldedPostType getFoldedPostType() const { return mFoldedPostType; }
    void setFoldedPostType(QEnums::FoldedPostType foldedPostType) { mFoldedPostType = foldedPostType; }

    int getThreadType() const { return mThreadType; }
    void setThreadType(int threadType) { mThreadType = threadType; }
    void addThreadType(QEnums::ThreadPostType threadType) { mThreadType |= threadType; }
    void removeThreadType(QEnums::ThreadPostType threadType) { mThreadType &= ~threadType; }
    int getThreadIndentLevel() const { return mThreadIndentLevel; }
    void setThreadIndentLevel(int indentLevel) { mThreadIndentLevel = indentLevel; }

    bool isHiddenPosts() const { return mHiddenPosts; }
    bool isNotFound() const { return mNotFound; }
    bool isBlocked() const { return mBlocked; }
    const BlockedAuthor& getBlockedAuthor() const { return mBlockedAuthor; }
    bool isNotSupported() const { return mNotSupported; }
    const QString& getUnsupportedType() const { return mUnsupportedType; }

    const std::vector<ATProto::ComATProtoLabel::Label::SharedPtr>& getLabels() const;
    const ContentLabelList& getLabelsIncludingAuthorLabels() const;

    const LanguageList& getLanguages() const;
    const Language* getFirstLanguage() const;
    bool hasLanguage() const;
    QString identifyLanguage(bool autoIdentify) const;

    bool isLanguageEdited() const { return mEditedLanguage; }
    void setEditedLanguage(bool edited) { mEditedLanguage = edited; }

    QStringList getMentionDids() const;
    std::vector<QString> getHashtags() const override;
    std::vector<QString> getCashtags() const override;
    std::vector<QString> getAllTags() const override;
    std::vector<QString> getWebLinks() const override;

    bool isPinned() const;
    void setPinned(bool pinned) { mPinned = pinned; }

    bool skipChronoCheck() const;

    int getThreadPostCount() const; // 0=no thread
    void setThreadPostCount(int postCount) { mThreadPostCount = postCount; }

    int getThreadPostIndex() const; // 1-indexed, 0=no thread
    void setThreadPostIndex(int postIndex) { mThreadPostIndex = postIndex; }

    QEnums::TripleBool isThread(bool forceCheck = false) const;
    bool isThreadReply() const;

    void setEditedPost(const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost,
                       const QString editedCid,
                       const std::optional<QDateTime>& editedAt);

    void setAtmoRsvpEventRecord(ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr record) { mAtmoRsvpEventRecord = record; }

    QJsonObject toJson() const;

private:
    bool hasEditedAltText(int index) const;

    // null is place holder for more posts (gap)
    ATProto::AppBskyFeed::PostView::SharedPtr mPost;

    // null if the post represents a reply ref.
    ATProto::AppBskyFeed::FeedViewPost::SharedPtr mFeedViewPost;

    BlockedAuthor mBlockedAuthor;

    QString mUri;
    QString mCid;

    QString mOverrideUri;
    QString mOverrideCid;

    QString mOverrideText;
    QString mOverrideFormattedText;

    QDateTime mOverrideIndexedAt;
    std::optional<bool> mOverrideIsReply;

    int mGapId = 0;

    // cursor to get more posts to fill the gap
    QString mGapCursor;

    bool mEndOfFeed = false;
    QEnums::PostType mPostType = QEnums::POST_STANDALONE;
    QEnums::FoldedPostType mFoldedPostType = QEnums::FOLDED_POST_NONE;
    int mThreadType = QEnums::THREAD_NONE;
    int mThreadIndentLevel = 0;

    // Timestamp to keep reply references in time sequence for the timeline
    QDateTime mReplyRefTimestamp;

    // Timestamp can be several ms off to fit in the chronological order.
    // We correct for those.
    // For reposts the deviation can be several seconds.
    QDateTime mTimelineTimestamp;

    // For posts not having all parent informations, the reply-to-author may
    // inferred from through other posts.
    std::optional<BasicProfile> mReplyToAuthor;
    bool mParentInThread = false;

    bool mHiddenPosts = false; // placeholder for hidden replies in thread view
    bool mBlocked = false;
    bool mNotFound = false;
    bool mNotSupported = false;
    QString mUnsupportedType;
    bool mIsBookmarked = false;

    QString mOverrideRepostUri;
    QString mOverrideLikeUri;
    std::optional<bool> mOverrideIsBookmarked;
    std::optional<bool> mOverrideThreadMuted;
    std::optional<bool> mOverrideEmbeddingDisabled;
    std::optional<bool> mOverrideReplyDisabled;

    std::optional<int> mOverrideReplyCount;
    std::optional<int> mOverrideRepostCount;
    std::optional<int> mOverrideLikeCount;
    std::optional<int> mOverrideQuoteCount;

    LanguageList mLanguages;
    ATProto::AppBskyFeed::ThreadgateView::SharedPtr mThreadgateView;

    bool mPinned = false;
    int mThreadPostCount = 0;
    int mThreadPostIndex = 0;
    std::optional<ContentLabelList> mLabelsIncludingAuthorLabels;

    // Only set for external having an atmo.rsvp link
    ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr mAtmoRsvpEventRecord;

    std::vector<bool> mEditedAltTexts;
    bool mEditedLanguage = false;

    // Set when locally edited
    ATProto::AppBskyFeed::Record::Post::SharedPtr mEditedPost;
    std::optional<QString> mEditedCid;
    std::optional<QDateTime> mEditedAt;

    static int sNextGapId;
};

struct PostReplyRef
{
    Post mRoot;
    Post mParent;
};

}
