// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "abstract_post_feed_model.h"
#include "author_cache.h"
#include "content_filter.h"
#include "content_filter_stats_model.h"
#include "focus_hashtags.h"
#include "list_cache.h"
#include "list_store.h"
#include "post_language_cache.h"
#include "post_thread_cache.h"
#include <atproto/lib/post_master.h>

namespace Skywalker {

static const Post NULL_POST;

const QString AbstractPostFeedModel::NULL_STRING;
const ListStore AbstractPostFeedModel::NULL_LIST_STORE;
const ContentFilterShowAll AbstractPostFeedModel::NULL_CONTENT_FILTER;
const MutedWordsNoMutes AbstractPostFeedModel::NULL_MATCH_WORDS;
const FocusHashtags AbstractPostFeedModel::NULL_FOCUS_HASHTAGS;
HashtagIndex AbstractPostFeedModel::NULL_HASHTAG_INDEX{0};

AbstractPostFeedModel::AbstractPostFeedModel(QObject* parent) :
    BaseType(NULL_STRING, parent),
    mFeedHide(NULL_LIST_STORE),
    mContentFilter(NULL_CONTENT_FILTER),
    mMutedWords(NULL_MATCH_WORDS),
    mFocusHashtags(NULL_FOCUS_HASHTAGS),
    mHashtags(NULL_HASHTAG_INDEX),
    mPostHydrator(nullptr)
{
}

AbstractPostFeedModel::AbstractPostFeedModel(const QString& userDid,
                                             const IListStore& feedHide,
                                             const IContentFilter& contentFilter,
                                             const IMatchWords& mutedWords, const FocusHashtags& focusHashtags,
                                             HashtagIndex& hashtags,
                                             UserSettings* userSettings,
                                             QObject* parent) :
    BaseType(userDid, parent),
    mFeedHide(feedHide),
    mContentFilter(contentFilter),
    mMutedWords(mutedWords),
    mFocusHashtags(focusHashtags),
    mHashtags(hashtags),
    mUserSettings(userSettings),
    mPostHydrator(userSettings)
{
    Q_ASSERT(mUserSettings);

    connect(&AuthorCache::instance(), &AuthorCache::profileAdded, this,
            [this](const QString& did) {
                authorAdded(did);
                labelerAdded(did);
            },
            Qt::QueuedConnection);

    connect(&PostLanguageCache::instance(), &PostLanguageCache::postAdded, this,
            [this](const QString& uri){ postIdentifiedLanguageChanged(uri); }, Qt::QueuedConnection);

    connect(&PostThreadCache::instance(), &PostThreadCache::postAdded, this,
            [this](const QString& uri){ postIsThreadChanged(uri); }, Qt::QueuedConnection);

    connect(&ListCache::instance(), &ListCache::listAdded, this,
            [this](const QString& uri){ listAdded(uri); }, Qt::QueuedConnection);
}

void AbstractPostFeedModel::setContentFilterStatsEnabled(bool enabled)
{
    mContentFilterStats.setEnabled(enabled);
}

void AbstractPostFeedModel::setReverseFeed(bool reverse)
{
    qDebug() << "Reverse feed:" << reverse << mModelId;

    if (mReverseFeed != reverse)
    {
        flipPostsOrder();
        Q_ASSERT(mReverseFeed == reverse);
        emit reverseFeedChanged();
    }
}

void AbstractPostFeedModel::setOverrideLinkColor(const QString& color)
{
    mOverrideLinkColor = color;
    changeData({ int(Role::PostText) });
}

void AbstractPostFeedModel::clearOverrideLinkColor()
{
    mOverrideLinkColor.clear();
    changeData({ int(Role::PostText) });
}

int AbstractPostFeedModel::toPhysicalIndex(int visibleIndex) const
{
    if (!mReverseFeed)
        return visibleIndex;

    return mList.size() - 1 - visibleIndex;
}

int AbstractPostFeedModel::toVisibleIndex(int physicalIndex, std::optional<int> feedSize) const
{
    if (!mReverseFeed)
        return physicalIndex;

    if (!feedSize)
        feedSize = mList.size();

    return *feedSize - 1 - physicalIndex;
}

void AbstractPostFeedModel::clearFeed()
{
    mList.clear();
    mStoredCids.clear();
    mStoredCidQueue = {};
    mContentFilterStats.clear();
    mCursor.clear();
    setEndOfFeed(false);
    setChronological(true);
    LocalPostModelChanges::clearLocalChanges();
    LocalAuthorModelChanges::clearLocalChanges();
    clearLocalProfileChanges();
}

void AbstractPostFeedModel::deletePost(int visibleIndex)
{
    mList.erase(mList.begin() + toPhysicalIndex(visibleIndex));
}

void AbstractPostFeedModel::storeCid(const QString& cid)
{
    mStoredCids.insert(cid);
    mStoredCidQueue.push(cid);
}

void AbstractPostFeedModel::removeStoredCid(const QString& cid)
{
    // We leave the cid's in the chronological queues. They don't do
    // harm. At cleanup, the non-stored cid's will be removed from the queue.
    mStoredCids.erase(cid);
}

void AbstractPostFeedModel::cleanupStoredCids()
{
    while (mStoredCids.size() > MAX_TIMELINE_SIZE && !mStoredCidQueue.empty())
    {
        const auto& cid = mStoredCidQueue.front();
        mStoredCids.erase(cid);
        mStoredCidQueue.pop();
    }

    if (mStoredCidQueue.empty())
    {
        Q_ASSERT(mStoredCids.empty());
        qWarning() << "Stored cid set should have been empty:" << mStoredCids.size();
        mStoredCids.clear();
    }

    qDebug() << "Stored cid set:" << mStoredCids.size() << "cid queue:" << mStoredCidQueue.size();
}

std::pair<QEnums::HideReasonType, ContentFilterStats::Details> AbstractPostFeedModel::mustHideContent(const Post& post) const
{
    const auto& author = post.getAuthor();
    const auto repostedBy = post.getRepostedBy();

    if (author.getViewer().isMuted())
    {
        qDebug() << "Hide post of muted author:" << author.getHandleOrDid() << post.getCid();
        return { QEnums::HIDE_REASON_MUTED_AUTHOR, author };
    }

    if (repostedBy && repostedBy->getViewer().isMuted())
    {
        qDebug() << "Hide repost of muted author:" << repostedBy->getHandleOrDid() << post.getCid();
        return { QEnums::HIDE_REASON_MUTED_AUTHOR, *repostedBy };
    }

    if (mFeedHide.contains(author.getDid()))
    {
        qDebug () << "Hide post from author:" << author.getHandleOrDid();
        return { QEnums::HIDE_REASON_HIDE_FROM_FOLLOWING_FEED, author };
    }

    if (repostedBy && mFeedHide.contains(repostedBy->getDid()))
    {
        qDebug () << "Hide repost from author:" << repostedBy->getHandleOrDid();
        return { QEnums::HIDE_REASON_HIDE_FROM_FOLLOWING_FEED, *repostedBy };
    }

    const auto& postLabels = post.getLabelsIncludingAuthorLabels();
    const auto [visibility, warning, labelIndex] = mContentFilter.getVisibilityAndWarning(
        author, postLabels, mOverrideAdultVisibility);

    if (visibility == QEnums::CONTENT_VISIBILITY_HIDE_POST)
    {
        qDebug() << "Hide post:" << post.getCid() << warning;

        if (labelIndex >= 0 && labelIndex < postLabels.size())
            return { QEnums::HIDE_REASON_LABEL, postLabels[labelIndex] };
        else
            return { QEnums::HIDE_REASON_LABEL, nullptr };
    }

    if (auto match = mMutedWords.match(post); match.first)
    {
        qDebug() << "Hide post due to muted words" << post.getCid();
        return { QEnums::HIDE_REASON_MUTED_WORD, MutedWordEntry(match.second) };
    }

    const auto& record = post.getRecordViewFromRecordOrRecordWithMedia();
    const auto* recordWordIndex = record ? record->getRecordWordIndex() : nullptr;

    if (recordWordIndex)
    {
        if (auto match = mMutedWords.match(*recordWordIndex); match.first)
        {
            qDebug() << "Hide post due to muted words in record" << post.getCid();
            return { QEnums::HIDE_REASON_MUTED_WORD, MutedWordEntry(match.second) };
        }
    }

    return { QEnums::HIDE_REASON_NONE, nullptr };
}

void AbstractPostFeedModel::preprocess(const Post& post)
{
    indexHashtags(post);
    identifyThreadPost(post);
}

std::tuple<std::optional<size_t>, bool> AbstractPostFeedModel::findOverlapStart(const AbstractPage& page, size_t feedIndex) const
{
    Q_ASSERT(mList.size() > feedIndex);
    QString cidFirstStoredPost;
    QDateTime timestampFirstStoredPost;
    bool overlapDiscardedPost = false;

    for (size_t i = feedIndex; i < mList.size(); ++i)
    {
        const auto& post = mList[i];

        if (post.skipChronoCheck())
            continue;

        cidFirstStoredPost = post.getCid();
        timestampFirstStoredPost = post.getTimelineTimestamp();
        break;
    }

    if (cidFirstStoredPost.isEmpty())
    {
        qWarning() << "There are no real posts in the feed!";
        return {};
    }

    if (!page.mOldestDiscaredTimestamp.isNull() && !timestampFirstStoredPost.isNull() &&
        page.mOldestDiscaredTimestamp < timestampFirstStoredPost)
    {
        overlapDiscardedPost = true;
    }

    for (size_t i = 0; i < page.mFeed.size(); ++i)
    {
        const auto& post = page.mFeed[i];

        // Check on timestamp because of repost.
        // A repost will have the cid of the original post.
        // We also put the parent/root of a reply in the timeline with the
        // timestamp of the reply.
        if (cidFirstStoredPost == post.getCid() && timestampFirstStoredPost == post.getTimelineTimestamp())
        {
            qDebug() << "Matching overlap index found:" << i;
            return {i, overlapDiscardedPost};
        }

        if (timestampFirstStoredPost > post.getTimelineTimestamp())
        {
            qDebug() << "Overlap start on timestamp found:" << i << timestampFirstStoredPost << post.getTimelineTimestamp();
            return {i, overlapDiscardedPost};
        }
    }

    // NOTE: the gap may be empty when the last post in the page is the predecessor of
    // the first post the stored feed. There is no way of knowing.
    qDebug() << "No overlap found, there is a gap";
    return {std::nullopt, overlapDiscardedPost};
}

std::optional<size_t> AbstractPostFeedModel::findOverlapEnd(const AbstractPage& page, size_t feedIndex) const
{
    Q_ASSERT(!page.mFeed.empty());
    const auto& cidLastPagePost = page.mFeed.back().getCid();
    const auto& timestampLastPagePost = page.mFeed.back().getTimelineTimestamp();

    for (size_t i = feedIndex; i < mList.size(); ++ i)
    {
        const auto& post = mList[i];

        if (post.skipChronoCheck())
            continue;

        if (cidLastPagePost == post.getCid() && timestampLastPagePost == post.getTimelineTimestamp())
        {
            qDebug() << "Last matching overlap index found:" << i;
            return i;
        }

        if (timestampLastPagePost >= post.getTimelineTimestamp())
        {
            qDebug() << "Overlap end on timestamp found:" << i << timestampLastPagePost << post.getTimelineTimestamp();
            return i;
        }
    }

    qWarning() << "No overlap found, page exceeds end of stored feed";
    return {};
}


void AbstractPostFeedModel::setChronological(bool chronological)
{
    if (mChronological != chronological)
    {
        mChronological = chronological;
        emit chronologicalChanged();
    }
}

void AbstractPostFeedModel::indexHashtags(const Post& post)
{
    const auto hashtags = post.getHashtags();

    for (const auto& tag : hashtags)
        mHashtags.insert(tag);
}

void AbstractPostFeedModel::identifyThreadPost(const Post& post)
{
    const QString replyRootUri = post.getReplyRootUri();

    if (replyRootUri.isEmpty())
        return;

    if (post.getReplyToUri() == replyRootUri && post.getAuthorDid() == post.getReplyRootAuthorDid())
    {
        qDebug() << "Post is thread:" << replyRootUri;
        auto& postThreadCache = PostThreadCache::instance();
        postThreadCache.put(replyRootUri, true);
    }
}

const Post& AbstractPostFeedModel::firstPost() const
{
    if (mList.empty())
    {
        qWarning() << "Feed is empty:" << getFeedName();
        return NULL_POST;
    }

    return mList.front();
}

const Post& AbstractPostFeedModel::getPost(int visibleIndex) const
{
    if (visibleIndex < 0 || visibleIndex >= (int)mList.size())
    {
        qWarning() << "Invalid index:" << visibleIndex << "size:" << mList.size() << "modelId:" << mModelId;
        return NULL_POST;
    }

    return mList.at(toPhysicalIndex(visibleIndex));
}

Post& AbstractPostFeedModel::getPost(int visibleIndex)
{
    const Post& post = const_cast<const AbstractPostFeedModel*>(this)->getPost(visibleIndex);
    return const_cast<Post&>(post);
}

void AbstractPostFeedModel::unfoldPosts(int startVisibleIndex)
{
    qDebug() << "Unfold posts:" << startVisibleIndex;

    if (startVisibleIndex < 0 || startVisibleIndex >= (int)mList.size())
    {
        qWarning() << "Invalid index:" << startVisibleIndex << "size:" << mList.size();
        return;
    }

    for (int i = startVisibleIndex; i < (int)mList.size(); ++i)
    {
        auto& post = mList[toPhysicalIndex(i)];

        if (post.getFoldedPostType() == QEnums::FOLDED_POST_NONE)
            break;

        post.setFoldedPostType(QEnums::FOLDED_POST_NONE);
    }

    changeData({ int(Role::PostFoldedType) });
}

QDateTime AbstractPostFeedModel::lastTimestamp() const
{
    auto it = mList.rbegin();

    while (it != mList.rend() && it->skipChronoCheck())
        ++it;

    if (it == mList.rend())
        return {};

    return it->getTimelineTimestamp();
}

int AbstractPostFeedModel::findTimestamp(QDateTime timestamp, const QString& cid) const
{
    qDebug() << "Find timestamp:" << timestamp << "cid:" << cid;
    int foundIndex = 0;

    for (int i = mList.size() - 1; i >= 0; --i)
    {
        const Post& post = mList[i];

        if (post.skipChronoCheck())
            continue;

        if (post.getTimelineTimestamp() == timestamp)
        {       
            if (cid.isEmpty() || post.getCid() == cid)
                return toVisibleIndex(i);

            if (foundIndex == 0)
                foundIndex = i;
        }
        else if (post.getTimelineTimestamp() > timestamp && mChronological)
        {
            return toVisibleIndex(foundIndex > 0 ? foundIndex : i);
        }
    }

    return toVisibleIndex(foundIndex);
}

int AbstractPostFeedModel::findPost(const QString& cid) const
{
    for (int i = mList.size() - 1; i >= 0; --i)
    {
        const Post& post = mList[i];

        if (post.getCid() == cid)
            return toVisibleIndex(i);
    }

    return -1;
}

int AbstractPostFeedModel::lastRowIndex() const
{
    return mList.empty() ? -1 : toVisibleIndex(mList.size() - 1);
}

int AbstractPostFeedModel::nextPostVisibleIndex(int visibleIndex) const
{
    int physicalIndex = toPhysicalIndex(visibleIndex);
    ++physicalIndex;
    return toVisibleIndex(physicalIndex);
}

QDateTime AbstractPostFeedModel::getPostTimelineTimestamp(int visibleIndex) const
{
    if (visibleIndex < 0 || visibleIndex >= (int)mList.size())
        return {};

    return mList[toPhysicalIndex(visibleIndex)].getTimelineTimestamp();
}

QString AbstractPostFeedModel::getPostCid(int visibleIndex) const
{
    if (visibleIndex < 0 || visibleIndex >= (int)mList.size())
        return {};

    return mList[toPhysicalIndex(visibleIndex)].getCid();
}

void AbstractPostFeedModel::setGetFeedInProgress(bool inProgress)
{
    if (inProgress != mGetFeedInProgress)
    {
        BaseType::setGetFeedInProgress(inProgress);

        if (mGetFeedInProgress)
            clearFeedError();
    }
}

void AbstractPostFeedModel::setAutoUpdateInProgress(bool inProgress)
{
    if (inProgress != mAutoUpdateInProgress)
    {
        mAutoUpdateInProgress = inProgress;
        emit autoUpdateInProgressChanged();
    }
}

void AbstractPostFeedModel::setFeedError(const QString& error)
{
    if (error != mFeedError)
    {
        mFeedError = error;
        emit feedErrorChanged();
    }
}

void AbstractPostFeedModel::setFeedSyncWarning(const QString& warning)
{
    if (warning != mFeedSyncWarning)
    {
        mFeedSyncWarning = warning;
        emit feedSyncWarningChanged();
    }
}

void AbstractPostFeedModel::backupAndClearFeed()
{
    beginResetModel();
    mBackupFeed.clear();
    mList.swap(mBackupFeed);
    endResetModel();
}

void AbstractPostFeedModel::restoreFeed()
{
    beginResetModel();
    mList.clear();
    mList.swap(mBackupFeed);
    endResetModel();
}

bool AbstractPostFeedModel::empty() const
{
    return mList.empty();
}

QVariant AbstractPostFeedModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= (int)mList.size())
        return {};

    const int physicalIndex = toPhysicalIndex(index.row());
    const auto& post = mList[physicalIndex];
    const auto* change = LocalPostModelChanges::getLocalChange(post.getCid());

    switch (Role(role))
    {
    case Role::UserDid:
        return mUserDid;
    case Role::Author:
    {
        auto author = !post.isBlocked() ? post.getAuthor() : post.getBlockedAuthor().getAuthor();
        const BasicProfile* profileChange = getProfileChange(author.getDid());

        if (profileChange)
            author = *profileChange;

        const auto* authorChange = LocalAuthorModelChanges::getLocalChange(author.getDid());

        if (authorChange) {
            ProfileViewerState& viewer = author.getViewer();

            if (authorChange->mBlockingUri)
                viewer.setBlocking(*authorChange->mBlockingUri);

            if (authorChange->mFollowingUri)
                viewer.setFollowing(*authorChange->mFollowingUri);

            if (authorChange->mMuted)
                viewer.setMuted(*authorChange->mMuted);
        }

        return QVariant::fromValue(author);
    }
    case Role::PostText:
        return post.getFormattedText(mFocusHashtags.getNormalizedMatchHashtags(post), mOverrideLinkColor);
    case Role::PostPlainText:
        return post.getText();
    case Role::PostTextMetaInfo:
        return QVariant::fromValue(post.getTextMetaInfo());
    case Role::PostLanguages:
        return QVariant::fromValue(post.getLanguages());
    case Role::PostIdentifiedLanguage:
        return post.identifyLanguage(true);
    case Role::PostIsLanguageEdited:
        return post.isLanguageEdited();
    case Role::PostUri:
        return post.getUri();
    case Role::PostCid:
        return post.getCid();
    case Role::PostIndexedDateTime:
        return post.getIndexedAt();
    case Role::PostEditedDateTime:
        return post.getEditedAt();
    case Role::PostIndexedSecondsAgo:
        return double((QDateTime::currentDateTimeUtc() - post.getIndexedAt()) / 1s);
    case Role::PostHasUnknownEmbed:
        return post.hasUnknownEmbed();
    case Role::PostUnknownEmbedType:
        return post.getUnknownEmbedType();
    case Role::PostImages:
        return QVariant::fromValue(post.getImages());
    case Role::PostVideo:
    {
        auto video = post.getVideoView();
        return video ? QVariant::fromValue(*video) : QVariant{};
    }
    case Role::PostExternal:
    {
        auto external = post.getExternalView();
        return external ? QVariant::fromValue(*external) : QVariant{};
    }
    case Role::PostRepostedByAuthor:
    {
        const auto& repostedBy = post.getRepostedBy();

        if (!repostedBy)
            return QVariant::fromValue(BasicProfile{});

        const BasicProfile* profileChange = getProfileChange(repostedBy->getDid());
        return QVariant::fromValue(profileChange ? *profileChange : *repostedBy);
    }
    case Role::PostReasonRepostUri:
        return post.getReasonRepostUri();
    case Role::PostReasonRepostCid:
        return post.getReasonRepostCid();
    case Role::PostRecord:
    {
        auto postRecord = post.getRecordView();
        RecordView* record = postRecord.get();

        if (!record)
            return QVariant{};

        if (change)
        {
            if (change->mDetachedRecord)
                record = change->mDetachedRecord.get();
            else if (change->mReAttachedRecord)
                record = change->mReAttachedRecord.get();
        }

        if (record->isReply())
        {
            const QString did = record->getReplyToAuthorDid();

            if (!did.isEmpty() && !AuthorCache::instance().contains(did))
                QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });
        }
        else
        {
            if (record->isThread() == QEnums::TRIPLE_BOOL_UNKNOWN)
                QTimer::singleShot(0, this, [postUri=record->getUri()]{ PostThreadCache::instance().putPost(postUri); });
        }

        if (record->getBlocked())
        {
            const auto& blockedAuthor = record->getBlockedAuthor();
            const QString did = blockedAuthor.getDid();
            const QString listUri = blockedAuthor.getBlockingByListUri();

            if (!did.isEmpty() && !AuthorCache::instance().contains(did))
                QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });

            if (!listUri.isEmpty() && blockedAuthor.getBlockingByList().isNull())
                QTimer::singleShot(0, this, [listUri]{ ListCache::instance().putList(listUri); });
        }

        const auto& recordLabels = record->getLabelsIncludingAuthorLabels();
        auto [visibility, warning, labelIndex] = mContentFilter.getVisibilityAndWarning(
            record->getAuthor(), recordLabels, mOverrideAdultVisibility);
        record->setContentVisibility(visibility);
        record->setContentWarning(warning);
        record->setContentLabeler(getContentLabeler(visibility, recordLabels, labelIndex));
        record->setMutedReason(mMutedWords);
        return QVariant::fromValue(*record);
    }
    case Role::PostRecordWithMedia:
    {
        auto recordWithMedia = post.getRecordWithMediaView();

        if (!recordWithMedia)
            return QVariant{};

        if (change)
        {
            if (change->mDetachedRecord)
                recordWithMedia->setRecord(change->mDetachedRecord);
            else if (change->mReAttachedRecord)
                recordWithMedia->setRecord(change->mReAttachedRecord);
        }

        auto& record = recordWithMedia->getRecord();

        if (record.isReply())
        {
            const QString did = record.getReplyToAuthorDid();

            if (!did.isEmpty() && !AuthorCache::instance().contains(did))
                QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });
        }
        else
        {
            if (record.isThread() == QEnums::TRIPLE_BOOL_UNKNOWN)
                QTimer::singleShot(0, this, [postUri=record.getUri()]{ PostThreadCache::instance().putPost(postUri); });
        }

        if (record.getBlocked())
        {
            const auto& blockedAuthor = record.getBlockedAuthor();
            const QString did = blockedAuthor.getDid();
            const QString listUri = blockedAuthor.getBlockingByListUri();

            if (!did.isEmpty() && !AuthorCache::instance().contains(did))
                QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });

            if (!listUri.isEmpty() && blockedAuthor.getBlockingByList().isNull())
                QTimer::singleShot(0, this, [listUri]{ ListCache::instance().putList(listUri); });
        }

        const auto& recordLabels = record.getLabelsIncludingAuthorLabels();
        const auto [visibility, warning, labelIndex] = mContentFilter.getVisibilityAndWarning(
            record.getAuthor(), recordLabels, mOverrideAdultVisibility);
        record.setContentVisibility(visibility);
        record.setContentWarning(warning);
        record.setContentLabeler(getContentLabeler(visibility, recordLabels, labelIndex));
        record.setMutedReason(mMutedWords);
        return QVariant::fromValue(*recordWithMedia);
    }
    case Role::PostType:
        return post.getPostType();
    case Role::PostFoldedType:
        return post.getFoldedPostType();
    case Role::PostThreadType:
        return post.getThreadType();
    case Role::PostThreadIndentLevel:
        return post.getThreadIndentLevel();
    case Role::PostIsPlaceHolder:
        return post.isPlaceHolder();
    case Role::PostGapId:
        return post.getGapId();
    case Role::PostHiddenPosts:
        return post.isHiddenPosts();
    case Role::PostNotFound:
        return post.isNotFound();
    case Role::PostBlocked:
        return post.isBlocked() || getLocallyBlocked(post.getAuthor().getDid());
    case Role::PostBlockedAuthor:
    {
        const auto& blockedAuthor = post.getBlockedAuthor();
        const QString did = blockedAuthor.getDid();
        const QString listUri = blockedAuthor.getBlockingByListUri();

        if (!did.isEmpty() && !AuthorCache::instance().contains(did))
            QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });

        if (!listUri.isEmpty() && blockedAuthor.getBlockingByList().isNull())
            QTimer::singleShot(0, this, [listUri]{ ListCache::instance().putList(listUri); });

        return QVariant::fromValue(blockedAuthor);
    }
    case Role::PostNotSupported:
        return post.isNotSupported();
    case Role::PostUnsupportedType:
        return post.getUnsupportedType();
    case Role::PostIsReply:
        return post.isReply();
    case Role::PostParentInThread:
        return post.isParentInThread();
    case Role::PostReplyToAuthor:
    {
        if (!post.isReply())
            return {};

        const auto author = post.getReplyToAuthor();

        if (!author)
        {
            const QString did = post.getReplyToAuthorDid();

            if (!did.isEmpty())
                QTimer::singleShot(0, this, [did]{ AuthorCache::instance().putProfile(did); });

            return {};
        }

        const BasicProfile* profileChange = getProfileChange(author->getDid());
        return QVariant::fromValue(profileChange ? *profileChange : *author);
    }
    case Role::PostReplyRootAuthorDid:
        return post.getReplyToAuthorDid();
    case Role::PostReplyRootCid:
        return post.getReplyRootCid();
    case Role::PostReplyRootUri:
        return post.getReplyRootUri();
    case Role::PostMentionDids:
        return post.getMentionDids();
    case Role::PostFeedContext:
        return post.getFeedContext();
    case Role::PostReplyCount:
        return post.getReplyCount() + (change ? change->getReplyCountDelta() : 0);
    case Role::PostRepostCount:
        return post.getRepostCount() + (change ? change->getRepostCountDelta(post) : 0);
    case Role::PostLikeCount:
        return post.getLikeCount() + (change ? change->getLikeCountDelta(post) : 0);
    case Role::PostQuoteCount:
        return post.getQuoteCount() + (change ? change->getQuoteCountDelta() : 0);
    case Role::PostRepostUri:
        return change && change->mRepostUri ? *change->mRepostUri : post.getRepostUri();
    case Role::PostRepostTransient:
        return change ? change->mRepostTransient : false;
    case Role::PostLikeUri:
        return change && change->mLikeUri ? *change->mLikeUri : post.getLikeUri();
    case Role::PostLikeTransient:
        return change ? change->mLikeTransient : false;
    case Role::PostThreadMuted:
    {
        const auto* uriChange = getLocalUriChange(post.isReply() ? post.getReplyRootUri() : post.getUri());
        return uriChange && uriChange->mThreadMuted ? *uriChange->mThreadMuted : post.isThreadMuted();
    }
    case Role::PostReplyDisabled:
        return post.isReplyDisabled();
    case Role::PostEmbeddingDisabled:
        return post.isEmbeddingDisabled();
    case Role::PostViewerStatePinned:
        return change && change->mViewerStatePinned ? *change->mViewerStatePinned : post.isViewerStatePinned();
    case Role::PostThreadgateUri:
    {
        if (!post.isReply())
            return change && change->mThreadgateUri ? *change->mThreadgateUri : post.getThreadgateUri();

        const QString rootCid = post.getReplyRootCid();
        const auto* rootChange = !rootCid.isEmpty() ? LocalPostModelChanges::getLocalChange(rootCid) : nullptr;
        return rootChange && rootChange->mThreadgateUri ? *rootChange->mThreadgateUri : post.getThreadgateUri();
    }
    case Role::PostReplyRestriction:
    {
        if (!post.isReply())
            return change && change->mReplyRestriction != QEnums::REPLY_RESTRICTION_UNKNOWN ? change->mReplyRestriction : post.getReplyRestriction();

        const QString rootCid = post.getReplyRootCid();
        const auto* rootChange = !rootCid.isEmpty() ? LocalPostModelChanges::getLocalChange(rootCid) : nullptr;
        return rootChange && rootChange->mReplyRestriction != QEnums::REPLY_RESTRICTION_UNKNOWN ? rootChange->mReplyRestriction : post.getReplyRestriction();
    }
    case Role::PostReplyRestrictionLists:
    {
        if (!post.isReply())
            return QVariant::fromValue(change && change->mReplyRestrictionLists ? *change->mReplyRestrictionLists : post.getReplyRestrictionLists());

        const QString rootCid = post.getReplyRootCid();
        const auto* rootChange = !rootCid.isEmpty() ? LocalPostModelChanges::getLocalChange(rootCid) : nullptr;
        return QVariant::fromValue(rootChange && rootChange->mReplyRestrictionLists ? *rootChange->mReplyRestrictionLists : post.getReplyRestrictionLists());
    }
    case Role::PostHiddenReplies:
    {
        if (!post.isReply())
            return change && change->mHiddenReplies ? *change->mHiddenReplies : post.getHiddenReplies();

        const QString rootCid = post.getReplyRootCid();
        const auto* rootChange = !rootCid.isEmpty() ? LocalPostModelChanges::getLocalChange(rootCid) : nullptr;
        return rootChange && rootChange->mHiddenReplies ? *rootChange->mHiddenReplies : post.getHiddenReplies();
    }
    case Role::PostIsHiddenReply:
    {
        if (!post.isReply())
            return change && change->mHiddenReplies ? change->mHiddenReplies->contains(post.getUri()) : post.isHiddenReply();

        const QString rootCid = post.getReplyRootCid();
        const auto* rootChange = !rootCid.isEmpty() ? LocalPostModelChanges::getLocalChange(rootCid) : nullptr;
        return rootChange && rootChange->mHiddenReplies ? rootChange->mHiddenReplies->contains(post.getUri()) : post.isHiddenReply();
    }
    case Role::PostBookmarked:
        return change && change->mBookmarked ? *change->mBookmarked : post.isBookmarked();
    case Role::PostBookmarkTransient:
        return change ? change->mBookmarkTransient : false;
    case Role::PostFeedback:
        return change ? change->mFeedback : QEnums::FEEDBACK_NONE;
    case Role::PostFeedbackTransient:
        return change ? change->mFeedbackTransient : QEnums::FEEDBACK_NONE;
    case Role::PostLabels:
        return QVariant::fromValue(ContentFilter::getContentLabels(post.getLabels()));
    case Role::PostContentVisibility:
    {
        const auto [visibility, _, __] = mContentFilter.getVisibilityAndWarning(
            post.getAuthor(), post.getLabelsIncludingAuthorLabels(), mOverrideAdultVisibility);
        return visibility;
    }
    case Role::PostContentWarning:
    {
        const auto [_, warning, __] = mContentFilter.getVisibilityAndWarning(
            post.getAuthor(), post.getLabelsIncludingAuthorLabels(), mOverrideAdultVisibility);
        return warning;
    }
    case Role::PostContentLabeler:
    {
        const auto& labels = post.getLabelsIncludingAuthorLabels();
        const auto [visibility, _, labelIndex] = mContentFilter.getVisibilityAndWarning(
            post.getAuthor(), labels, mOverrideAdultVisibility);
        const auto labeler = getContentLabeler(visibility, labels, labelIndex);
        return QVariant::fromValue(labeler);
    }
    case Role::PostMutedReason:
    {
        if (post.getAuthor().getViewer().isMuted())
            return QEnums::MUTED_POST_AUTHOR;

        if (mMutedWords.match(post).first)
            return QEnums::MUTED_POST_WORDS;

        return QEnums::MUTED_POST_NONE;
    }
    case Role::PostHighlightColor:
    {
        const QColor color = mFocusHashtags.highlightColor(post);
        return color.isValid() ? color.name() : "transparent";
    }
    case Role::PostIsPinned:
        return post.isPinned();
    case Role::PostThreadPostCount:
        return post.getThreadPostCount();
    case Role::PostThreadPostIndex:
        return post.getThreadPostIndex();
    case Role::PostIsThread:
    {
        const auto isThread = post.isThread();

        switch (isThread)
        {
        case QEnums::TRIPLE_BOOL_NO:
            return false;
        case QEnums::TRIPLE_BOOL_YES:
            return true;
        case QEnums::TRIPLE_BOOL_UNKNOWN:
            QTimer::singleShot(0, this, [postUri=post.getUri()]{ PostThreadCache::instance().putPost(postUri); });
            return false;
        }

        qWarning() << "Invalid isThread:" << isThread;
        return false;
    }
    case Role::PostIsThreadReply:
        return post.isThreadReply();
    case Role::PostLocallyDeleted:
    {
        if (getLocallyBlocked(post.getAuthor().getDid()))
            return true;

        if (!change)
            return false;

        if (change->mPostDeleted)
            return true;

        if (!change->mRepostUri)
            return false;

        auto repostedBy = post.getRepostedBy();
        if (!repostedBy)
            return false;

        if (getLocallyBlocked(repostedBy->getDid()))
            return true;

        if (repostedBy->getDid() != mUserDid)
            return false;

        return post.getRepostUri() != *change->mRepostUri;
    }
    case Role::FilteredPostHideReason:
        return QEnums::HIDE_REASON_NONE;
    case Role::FilteredPostHideDetail:
        return "";
    case Role::FilteredPostContentLabel:
        return QVariant::fromValue(ContentLabel{});
    case Role::EndOfFeed:
        return post.isEndOfFeed();
    }

    qWarning() << "Uknown role requested:" << role;
    return {};
}

void AbstractPostFeedModel::setEndOfFeed(bool endOfFeed)
{
    if (endOfFeed != mEndOfFeed)
    {
        mEndOfFeed = endOfFeed;
        emit endOfFeedChanged();
    }
}

QHash<int, QByteArray> AbstractPostFeedModel::roleNames() const
{
    static const QHash<int, QByteArray> roles{
        { int(Role::UserDid), "userDid" },
        { int(Role::Author), "author" },
        { int(Role::PostUri), "postUri" },
        { int(Role::PostCid), "postCid" },
        { int(Role::PostText), "postText" },
        { int(Role::PostPlainText), "postPlainText" },
        { int(Role::PostTextMetaInfo), "postTextMetaInfo" },
        { int(Role::PostLanguages), "postLanguages" },
        { int(Role::PostIdentifiedLanguage), "postIdentifiedLanguage" },
        { int(Role::PostIsLanguageEdited), "postIsLanguageEdited" },
        { int(Role::PostIndexedDateTime), "postIndexedDateTime" },
        { int(Role::PostEditedDateTime), "postEditedDateTime" },
        { int(Role::PostIndexedSecondsAgo), "postIndexedSecondsAgo" },
        { int(Role::PostRepostedByAuthor), "postRepostedByAuthor" },
        { int(Role::PostReasonRepostUri), "postReasonRepostUri" },
        { int(Role::PostReasonRepostCid), "postReasonRepostCid" },
        { int(Role::PostHasUnknownEmbed), "postHasUnknownEmbed" },
        { int(Role::PostUnknownEmbedType), "postUnknownEmbedType" },
        { int(Role::PostImages), "postImages" },
        { int(Role::PostVideo), "postVideo" },
        { int(Role::PostExternal), "postExternal" },
        { int(Role::PostRecord), "postRecord" },
        { int(Role::PostRecordWithMedia), "postRecordWithMedia" },
        { int(Role::PostType), "postType" },
        { int(Role::PostFoldedType), "postFoldedType" },
        { int(Role::PostThreadType), "postThreadType" },
        { int(Role::PostThreadIndentLevel), "postThreadIndentLevel" },
        { int(Role::PostIsPlaceHolder), "postIsPlaceHolder" },
        { int(Role::PostGapId), "postGapId" },
        { int(Role::PostHiddenPosts), "postHiddenPosts" },
        { int(Role::PostNotFound), "postNotFound" },
        { int(Role::PostBlocked), "postBlocked" },
        { int(Role::PostBlockedAuthor), "postBlockedAuthor" },
        { int(Role::PostNotSupported), "postNotSupported" },
        { int(Role::PostUnsupportedType), "postUnsupportedType" },
        { int(Role::PostIsReply), "postIsReply" },
        { int(Role::PostParentInThread), "postParentInThread" },
        { int(Role::PostReplyToAuthor), "postReplyToAuthor" },
        { int(Role::PostReplyRootAuthorDid), "postReplyRootAuthorDid" },
        { int(Role::PostReplyRootUri), "postReplyRootUri" },
        { int(Role::PostReplyRootCid), "postReplyRootCid" },
        { int(Role::PostMentionDids), "postMentionDids" },
        { int(Role::PostFeedContext), "postFeedContext" },
        { int(Role::PostReplyCount), "postReplyCount" },
        { int(Role::PostRepostCount), "postRepostCount" },
        { int(Role::PostLikeCount), "postLikeCount" },
        { int(Role::PostQuoteCount), "postQuoteCount" },
        { int(Role::PostRepostUri), "postRepostUri" },
        { int(Role::PostRepostTransient), "postRepostTransient" },
        { int(Role::PostLikeUri), "postLikeUri" },
        { int(Role::PostLikeTransient), "postLikeTransient" },
        { int(Role::PostThreadMuted), "postThreadMuted" },
        { int(Role::PostReplyDisabled), "postReplyDisabled" },
        { int(Role::PostEmbeddingDisabled), "postEmbeddingDisabled" },
        { int(Role::PostViewerStatePinned), "postViewerStatePinned" },
        { int(Role::PostThreadgateUri), "postThreadgateUri" },
        { int(Role::PostReplyRestriction), "postReplyRestriction" },
        { int(Role::PostReplyRestrictionLists), "postReplyRestrictionLists" },
        { int(Role::PostHiddenReplies), "postHiddenReplies" },
        { int(Role::PostIsHiddenReply), "postIsHiddenReply" },
        { int(Role::PostBookmarked), "postBookmarked" },
        { int(Role::PostBookmarkTransient), "postBookmarkTransient" },
        { int(Role::PostFeedback), "postFeedback" },
        { int(Role::PostFeedbackTransient), "postFeedbackTransient" },
        { int(Role::PostLabels), "postLabels" },
        { int(Role::PostContentVisibility), "postContentVisibility" },
        { int(Role::PostContentWarning), "postContentWarning" },
        { int(Role::PostContentLabeler), "postContentLabeler" },
        { int(Role::PostMutedReason), "postMutedReason" },
        { int(Role::PostHighlightColor), "postHighlightColor" },
        { int(Role::PostIsPinned), "postIsPinned" },
        { int(Role::PostThreadPostCount), "postThreadPostCount" },
        { int(Role::PostThreadPostIndex), "postThreadPostIndex" },
        { int(Role::PostIsThread), "postIsThread" },
        { int(Role::PostIsThreadReply), "postIsThreadReply" },
        { int(Role::PostLocallyDeleted), "postLocallyDeleted" },
        { int(Role::FilteredPostHideReason), "filteredPostHideReason" },
        { int(Role::FilteredPostHideDetail), "filteredPostHideDetail" },
        { int(Role::FilteredPostContentLabel), "filteredPostContentLabel" },
        { int(Role::EndOfFeed), "endOfFeed" }
    };

    return roles;
}

void AbstractPostFeedModel::beginRemoveRowsPhysical(int firstPhysicalIndex, int lastPhysicalIndex)
{
    if (!mReverseFeed)
        beginRemoveRows({}, firstPhysicalIndex, lastPhysicalIndex);
    else
        beginRemoveRows({}, toVisibleIndex(lastPhysicalIndex), toVisibleIndex(firstPhysicalIndex));
}

void AbstractPostFeedModel::beginInsertRowsPhysical(int firstPhysicalIndex, int lastPhysicalIndex)
{
    if (!mReverseFeed)
    {
        beginInsertRows({}, firstPhysicalIndex, lastPhysicalIndex);
    }
    else
    {
        const int newFeedSize = mList.size() + (lastPhysicalIndex - firstPhysicalIndex) + 1;
        beginInsertRows({}, toVisibleIndex(lastPhysicalIndex, newFeedSize),
                        toVisibleIndex(firstPhysicalIndex, newFeedSize));
    }
}

void AbstractPostFeedModel::postIndexedSecondsAgoChanged()
{
    changeData({ int(Role::PostIndexedSecondsAgo) });
}

// For a change on a single post a single row change would be sufficient.
// However the model may have changed while waiting for a confirmation from the
// network about the change, so we don't know which row this CID is anymore.
// Also for reposts a CID may apply to multiple rows. Therefor all rows
// are marked as change. Performance seems not an issue.
void AbstractPostFeedModel::likeCountChanged()
{
    changeData({ int(Role::PostLikeCount) });
}

void AbstractPostFeedModel::repostTransientChanged()
{
    changeData({ int(Role::PostRepostTransient) });
}

void AbstractPostFeedModel::likeUriChanged()
{
    changeData({ int(Role::PostLikeUri) });
}

void AbstractPostFeedModel::likeTransientChanged()
{
    changeData({ int(Role::PostLikeTransient) });
}

void AbstractPostFeedModel::replyCountChanged()
{
    changeData({ int(Role::PostReplyCount) });
}

void AbstractPostFeedModel::repostCountChanged()
{
    changeData({ int(Role::PostRepostCount) });
}

void AbstractPostFeedModel::quoteCountChanged()
{
    changeData({ int(Role::PostQuoteCount) });
}

void AbstractPostFeedModel::repostUriChanged()
{
    changeData({ int(Role::PostRepostUri), int(Role::PostLocallyDeleted) });
}

void AbstractPostFeedModel::threadgateUriChanged()
{
    changeData({ int(Role::PostThreadgateUri) });
}

void AbstractPostFeedModel::replyRestrictionChanged()
{
    changeData({ int(Role::PostReplyRestriction) });
}

void AbstractPostFeedModel::replyRestrictionListsChanged()
{
    changeData({ int(Role::PostReplyRestrictionLists) });
}

void AbstractPostFeedModel::hiddenRepliesChanged()
{
    changeData({ int(Role::PostHiddenReplies), int(Role::PostIsHiddenReply) });
}

void AbstractPostFeedModel::threadMutedChanged()
{
    changeData({ int(Role::PostThreadMuted) });
}

void AbstractPostFeedModel::detachedRecordChanged()
{
    changeData({ int(Role::PostRecord), int(Role::PostRecordWithMedia) });
}

void AbstractPostFeedModel::reAttachedRecordChanged()
{
    changeData({ int(Role::PostRecord), int(Role::PostRecordWithMedia) });
}

void AbstractPostFeedModel::viewerStatePinnedChanged()
{
    changeData({ int(Role::PostViewerStatePinned) });
}

void AbstractPostFeedModel::postDeletedChanged()
{
    changeData({ int(Role::PostLocallyDeleted) });
}

void AbstractPostFeedModel::profileChanged()
{
    changeData({ int(Role::Author), int(Role::PostReplyToAuthor), int(Role::PostRepostedByAuthor) });
}

void AbstractPostFeedModel::locallyBlockedChanged()
{
    changeData({ int(Role::PostBlocked), int(Role::PostLocallyDeleted) });
}

void AbstractPostFeedModel::blockingUriChanged()
{
    changeData({ int(Role::Author) });
}

void AbstractPostFeedModel::followingUriChanged()
{
    changeData({ int(Role::Author) });
}

void AbstractPostFeedModel::mutedChanged()
{
    changeData({ int(Role::Author) });
}

void AbstractPostFeedModel::bookmarkedChanged()
{
    changeData({ int(Role::PostBookmarked) });
}

void AbstractPostFeedModel::bookmarkTransientChanged()
{
    changeData({ int(Role::PostBookmarkTransient) });
}

void AbstractPostFeedModel::feedbackChanged()
{
    changeData({ int(Role::PostFeedback) });
}

void AbstractPostFeedModel::feedbackTransientChanged()
{
    changeData({ int(Role::PostFeedbackTransient) });
}

void AbstractPostFeedModel::editedPostChanged(const QString&, const QString& cid, const QString& editedCid, const QDateTime& editedAt,
                                              const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost)
{
    const int index = findPost(cid);

    if (index < 0)
    {
        qDebug() << "Could not find edited post:" << getFeedName() << "cid:" << cid;
        return;
    }

    auto& post = getPost(index);

    if (post.isPlaceHolder())
    {
        qWarning() << "Post does not exist:" << getFeedName() << "cid:" << cid;
        return;
    }

    post.setEditedPost(editedPost, editedCid, editedAt);
    storeCid(editedCid);

    const QList<int> roles = {
        int(Role::PostCid),
        int(Role::PostText),
        int(Role::PostPlainText),
        int(Role::PostLanguages),
        int(Role::PostIdentifiedLanguage),
        int(Role::PostIsLanguageEdited),
        int(Role::PostEditedDateTime),
        int(Role::PostImages),
        int(Role::PostVideo),
        int(Role::PostRecordWithMedia)
    };

    emit dataChanged(createIndex(index, 0), createIndex(index, 0), roles);
}

// Easier would be to do this:
//
// changeData({ int(Role::PostIsThread), int(Role::PostRecord), int(Role::PostRecordWithMedia) });
//
// However the code below is faster as it will not trigger a redraw of all posts.
void AbstractPostFeedModel::postIsThreadChanged(const QString& postUri)
{
    const bool* isThread = PostThreadCache::instance().getIsThread(postUri);

    // If the post is not a thread, then model assumed correctly it is not a thread,
    // so no change in the GUI.
    if (!isThread || *isThread == false)
        return;

    postAndRecordChanged(postUri, Role::PostIsThread);
}

void AbstractPostFeedModel::postAndRecordChanged(const QString& postUri, Role role)
{
    for (int i = 0; i < (int)mList.size(); ++i)
    {
        const auto& post = mList[i];

        if (post.getUri() == postUri)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(role) });

        const auto postRecord = post.getRecordView();

        if (postRecord && postRecord->getUri() == postUri)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecord) });

        const auto recordWithMedia = post.getRecordWithMediaView();

        if (recordWithMedia)
        {
            const auto record = recordWithMedia->getRecordPtr();

            if (record && record->getUri() == postUri)
                emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecordWithMedia) });
        }
    }
}

void AbstractPostFeedModel::postIdentifiedLanguageChanged(const QString& postUri)
{
    const auto* languageInfo = PostLanguageCache::instance().getLanguageInfo(postUri);

    if (!languageInfo || languageInfo->mFromLanguageCode.isEmpty())
        return;

    postAndRecordChanged(postUri, Role::PostIdentifiedLanguage);
}

void AbstractPostFeedModel::authorAdded(const QString& did)
{
    for (int i = 0; i < (int)mList.size(); ++i)
    {
        const auto& post = mList[i];

        if (post.getReplyToAuthorDid() == did)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostReplyToAuthor) });

        if (post.getBlockedAuthor().getDid() == did)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostBlockedAuthor), int(Role::Author) });

        const auto postRecord = post.getRecordView();

        if (postRecord && postRecord->getReplyToAuthorDid() == did)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecord) });

        if (postRecord && postRecord->getBlockedAuthor().getDid() == did)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecord) });

        const auto recordWithMedia = post.getRecordWithMediaView();

        if (recordWithMedia)
        {
            const auto record = recordWithMedia->getRecordPtr();

            if (record && record->getReplyToAuthorDid() == did)
                emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecordWithMedia) });

            if (record && record->getBlockedAuthor().getDid() == did)
                emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecordWithMedia) });
        }
    }
}

void AbstractPostFeedModel::labelerAdded(const QString& did)
{
    const auto* profile = AuthorCache::instance().get(did);

    if (profile && profile->getAssociated().isLabeler())
        changeData({ int(Role::PostContentLabeler), int(Role::PostRecord), int(Role::PostRecordWithMedia) });
}

void AbstractPostFeedModel::listAdded(const QString& uri)
{
    for (int i = 0; i < (int)mList.size(); ++i)
    {
        const auto& post = mList[i];

        if (post.getBlockedAuthor().getBlockingByListUri() == uri)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostBlockedAuthor) });

        const auto postRecord = post.getRecordView();

        if (postRecord && postRecord->getBlockedAuthor().getBlockingByListUri() == uri)
            emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecord) });

        const auto recordWithMedia = post.getRecordWithMediaView();

        if (recordWithMedia)
        {
            const auto record = recordWithMedia->getRecordPtr();

            if (record && record->getBlockedAuthor().getBlockingByListUri() == uri)
                emit dataChanged(createIndex(toVisibleIndex(i), 0), createIndex(toVisibleIndex(i), 0), { int(Role::PostRecordWithMedia) });
        }
    }
}

BasicProfile AbstractPostFeedModel::getContentLabeler(QEnums::ContentVisibility visibility,
                                                      const ContentLabelList& labels,
                                                      int labelIndex) const
{
    if (visibility == QEnums::CONTENT_VISIBILITY_SHOW)
        return {};

    if (labelIndex < 0 || labelIndex >= labels.size())
        return {};

    const QString& labelerDid = labels[labelIndex].getDid();

    if (labelerDid.isEmpty())
        return {};

    const BasicProfile* profile = AuthorCache::instance().get(labelerDid);

    if (profile)
        return *profile;

    QTimer::singleShot(0, this, [labelerDid]{ AuthorCache::instance().putProfile(labelerDid); });
    return {};
}

ContentFilterStatsModel* AbstractPostFeedModel::createContentFilterStatsModel()
{
    qDebug() << "Feed size:" << mList.size() << "checked:" << mContentFilterStats.checkedPosts() << "filtered:" << mContentFilterStats.total();
    auto* model = new ContentFilterStatsModel(mContentFilterStats, mContentFilter, this);
    return model;
}

void AbstractPostFeedModel::addEndOfFeedPlaceHolder()
{
    beginInsertRowsPhysical(mList.size(), mList.size());
    mList.push_back(Post::createEndOfFeedPlaceHolder());
    endInsertRows();
}

void AbstractPostFeedModel::removeEndOfFeedPlaceHolder()
{
    if (mList.empty() || !mList.back().isPlaceHolder() || !mList.back().isEndOfFeed())
        return;

    beginRemoveRowsPhysical(mList.size() - 1, mList.size() - 1);
    mList.pop_back();
    endRemoveRows();
}

bool AbstractPostFeedModel::hasPostWithEditedLanguage() const
{
    for (const auto& post : mList)
    {
        if (post.isLanguageEdited())
            return true;
    }

    return false;
}

void AbstractPostFeedModel::flipPostsOrder()
{
    qDebug() << "Flip feed order, current reverse:" << mReverseFeed;
    beginResetModel();

    const int endIndex = mList.size() - 1;
    int threadStartIndex = -1;
    int threadEndIndex = -1;

    for (int i = 0; i <= endIndex; ++i)
    {
        auto& post = mReverseFeed ? mList[endIndex - i] : mList[i];

        switch (post.getPostType())
        {
        case QEnums::POST_ROOT:
            threadStartIndex = i;
            break;
        case QEnums::POST_LAST_REPLY:
            threadEndIndex = i;

            if (mReverseFeed)
                reversePosts(endIndex - threadEndIndex, endIndex - threadStartIndex);
            else
                reversePosts(threadStartIndex, threadEndIndex);

            threadStartIndex = -1;
            break;
        case QEnums::POST_REPLY:
        case QEnums::POST_STANDALONE:
        case QEnums::POST_THREAD:
            break;
        }
    }

    mReverseFeed = !mReverseFeed;
    endResetModel();
}

void AbstractPostFeedModel::reversePosts(int startPhysicalIndex, int endPhysicalIndex)
{
    qDebug() << "Reverse posts, start:" << startPhysicalIndex << "end:" << endPhysicalIndex;

    if (startPhysicalIndex < 0 || endPhysicalIndex < 0 || startPhysicalIndex > endPhysicalIndex)
    {
        qWarning() << "Invalid thread:" << startPhysicalIndex << endPhysicalIndex;
        return;
    }

    if (endPhysicalIndex >= (int)mList.size())
    {
        qWarning() << "Thread out of range:" << startPhysicalIndex << endPhysicalIndex << "size:" << mList.size();
        return;
    }

    if (mList[endPhysicalIndex].isEndOfFeed())
    {
        mList[startPhysicalIndex].setEndOfFeed(true);
        mList[endPhysicalIndex].setEndOfFeed(false);
    }

    std::reverse(mList.begin() + startPhysicalIndex, mList.begin() + endPhysicalIndex + 1);
}


void AbstractPostFeedModel::AbstractPage::setPosts(std::vector<Post> posts)
{
    mFeed.clear();

    for (auto& post : posts)
        mFeed.emplace_back(std::move(post));
}

void AbstractPostFeedModel::AbstractPage::pushPost(const Post& post)
{
    mFeed.push_back(post);
}

void AbstractPostFeedModel::AbstractPage::removeRepost(const QString& cid)
{
    for (auto it = mFeed.begin(); it != mFeed.end(); ++it)
    {
        if (it->isRepost() && it->getCid() == cid)
        {
            qDebug() << "Remove repost:" << cid;
            mFeed.erase(it);
            return;
        }
    }
}

void AbstractPostFeedModel::AbstractPage::chronoCheck()
{
    QDateTime prevTimestamp;
    Post* prevPost = nullptr;

    for (auto& post : mFeed)
    {
        if (post.skipChronoCheck())
            continue;

        const auto timestamp = post.getTimelineTimestamp();

        if (!prevTimestamp.isNull() && timestamp > prevTimestamp)
        {
            const auto dt = timestamp - prevTimestamp;
            qDebug() << "Not chronological prev:" << prevTimestamp << "post:" << timestamp << "dt:" << dt;
            qDebug() << "Not chronological prev:" << prevPost->isRepost() << prevPost->getText();
            qDebug() << "Not chronological post:" << post.isRepost() << post.getText();

            if (dt < MAX_CHRONO_DEVIATION_DT)
            {
                qDebug() << "Not chronological, change timestamp, dt:" << dt;
                post.setTimelineTimestamp(prevTimestamp);
            }
            else
            {
                mChronological = false;
                return;
            }
        }

        prevTimestamp = timestamp;
        prevPost = &post;
    }

    mChronological = true;
}

QDateTime AbstractPostFeedModel::AbstractPage::firstTimestamp() const
{
    auto it = mFeed.begin();

    while (it != mFeed.end() && it->skipChronoCheck())
        ++it;

    if (it == mFeed.end())
        return {};

    return it->getTimelineTimestamp();
}

}
