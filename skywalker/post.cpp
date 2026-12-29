// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "post.h"
#include "post_utils.h"
#include "author_cache.h"
#include "content_filter.h"
#include "link_utils.h"
#include "post_language_cache.h"
#include "post_thread_cache.h"
#include "unicode_fonts.h"
#include "user_settings.h"
#include "lexicon/draft.h"
#include "lexicon/lexicon.h"
#include <atproto/lib/at_uri.h>
#include <atproto/lib/xjson.h>
#include <atproto/lib/rich_text_master.h>
#include <atproto/lib/xjson.h>

namespace Skywalker {

using namespace std::chrono_literals;

// After this date the opThread params in app.bsky.feed.defs#feedViewPost are guaranteed to be set.
static const QDate DATE_OP_THREAD_COUNT_GUARANTEED{2026, 9, 25};

int Post::sNextGapId = 1;

Post Post::createGapPlaceHolder(const QString& gapCursor)
{
    Post post;
    post.mGapCursor = gapCursor;
    post.mGapId = sNextGapId++;
    return post;
}

Post Post::createHiddenPosts()
{
    Post post;
    post.mHiddenPosts = true;
    return post;
}

Post Post::createNotFound(const QString uri, const QString cid)
{
    Post post;
    post.mNotFound = true;
    post.mUri = uri;
    post.mCid = cid;
    return post;
}

Post Post::createBlocked(const QString uri, const QString cid, const BlockedAuthor blockedAuthor)
{
    Post post;
    post.mBlocked = true;
    post.mUri = uri;
    post.mCid = cid;
    post.mBlockedAuthor = blockedAuthor;
    return post;
}

Post Post::createNotSupported(const QString& unsupportedType)
{
    Post post;
    post.mNotSupported = true;
    post.mUnsupportedType = unsupportedType;
    return post;
}

Post Post::createEndOfFeedPlaceHolder()
{
    Post post;
    post.mEndOfFeed = true;
    return post;
}

Post Post::createPost(const ATProto::AppBskyFeed::ThreadElementType& threadElement, const ATProto::AppBskyFeed::ThreadgateView::SharedPtr& threadgateView)
{
    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(threadElement))
    {
        const auto threadPost = std::get<ATProto::AppBskyFeed::ThreadViewPost::SharedPtr>(threadElement);
        Q_ASSERT(threadPost);
        Q_ASSERT(threadPost->mPost);
        Post post(threadPost->mPost);
        post.mThreadgateView = threadgateView;
        return post;
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyFeed::NotFoundPost::SharedPtr>(threadElement))
    {
        return Post::createNotFound();
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyFeed::BlockedPost::SharedPtr>(threadElement))
    {
        auto blockedPost = std::get<ATProto::AppBskyFeed::BlockedPost::SharedPtr>(threadElement);
        return Post::createBlocked("", "", BlockedAuthor(blockedPost->mAuthor));
    }
    else if (ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(threadElement))
    {
        auto unknown = std::get<ATProto::UnknownVariant::SharedPtr>(threadElement);
        return Post::createNotSupported(unknown->mType);
    }

    Q_ASSERT(false);
    qWarning() << "Unexpected thread post type";
    return Post::createNotSupported("unknownType");
}

Post Post::createPost(const ATProto::AppBskyFeed::ReplyRef::ReplyElementType& replyElement)
{
    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(replyElement))
    {
        const auto postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(replyElement);
        Q_ASSERT(postView);
        return Post(postView);
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyFeed::NotFoundPost::SharedPtr>(replyElement))
    {
        return Post::createNotFound();
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyFeed::BlockedPost::SharedPtr>(replyElement))
    {
        auto blockedPost = std::get<ATProto::AppBskyFeed::BlockedPost::SharedPtr>(replyElement);
        return Post::createBlocked("", "", BlockedAuthor(blockedPost->mAuthor));
    }
    else if (ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(replyElement))
    {
        auto unknown = std::get<ATProto::UnknownVariant::SharedPtr>(replyElement);
        return Post::createNotSupported(unknown->mType);
    }

    Q_ASSERT(false);
    qWarning() << "Unexpected reply element";
    return Post::createNotSupported("unknownType");
}

Post::Post(const ATProto::AppBskyFeed::FeedViewPost::SharedPtr feedViewPost) :
    mFeedViewPost(feedViewPost)
{
    if (feedViewPost)
    {
        mPost = feedViewPost->mPost;

        // Cache authors to minimize network requests for authors later.
        const BasicProfile profile = BasicProfile(mPost->mAuthor);

        if (!profile.isNull())
            AuthorCache::instance().put(profile);

        if (feedViewPost->mReply)
        {
            if (feedViewPost->mReply->mGrandparentAuthor)
            {
                BasicProfile grandparent(feedViewPost->mReply->mGrandparentAuthor);
                AuthorCache::instance().put(grandparent);
            }
        }
    }
}

Post::Post(const ATProto::AppBskyFeed::PostView::SharedPtr postView) :
    mPost(postView)
{
    Q_ASSERT(postView);
    const BasicProfile profile = BasicProfile(mPost->mAuthor);

    if (!profile.isNull())
        AuthorCache::instance().put(profile);
}

const QString& Post::getCid() const
{
    if (!mOverrideCid.isEmpty())
        return mOverrideCid;

    if (mEditedCid)
        return *mEditedCid;

    return mPost ? mPost->mCid : mCid;
}

const QString& Post::getUri() const
{
    if (!mOverrideUri.isEmpty())
        return mOverrideUri;

    return mPost ? mPost->mUri : mUri;
}

QString Post::getText() const
{
    static const QString NO_STRING;

    if (!mOverrideText.isEmpty())
        return mOverrideText;

    if (!mPost)
        return NO_STRING;

    if (mEditedPost)
        return mEditedPost->mText;

    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
    {
        const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

        if (mustShowBridgyOriginalText(*record))
            return UnicodeFonts::toPlainText(*record->mBridgyOriginalText);

        return record->mText;
    }

    qWarning() << "Record type not supported";
    return NO_STRING;
}

QString Post::getFormattedText(const std::set<QString>& emphasizeHashtags, const QString& linkColor) const
{
    static const QString NO_STRING;

    if (!mOverrideFormattedText.isEmpty())
        return mOverrideFormattedText;

    if (!mPost)
        return NO_STRING;

    if (mEditedPost)
    {
        return ATProto::RichTextMaster::getFormattedPostText(
            *mEditedPost,
            linkColor.isEmpty() ? UserSettings::getCurrentLinkColor() : linkColor,
            emphasizeHashtags);
    }

    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
    {
        const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

        if (mustShowBridgyOriginalText(*record))
            return *record->mBridgyOriginalText;

        return ATProto::RichTextMaster::getFormattedPostText(
            *record,
            linkColor.isEmpty() ? UserSettings::getCurrentLinkColor() : linkColor,
            emphasizeHashtags);
    }

    if (ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(mPost->mRecord))
    {
        const auto unknownRecord = std::get<ATProto::UnknownVariant::SharedPtr>(mPost->mRecord);
        const QString text = "UNSUPPORTED:\n" + unknownRecord->mType;
        return ATProto::RichTextMaster::plainToHtml(text);
    }

    qWarning() << "Unexpected post record type";
    Q_ASSERT(false);
    return ATProto::RichTextMaster::plainToHtml("UNSUPPORTED POST RECORD");
}

TextMetaInfo Post::getTextMetaInfo() const
{
    if (!mOverrideText.isEmpty() || !mOverrideFormattedText.isEmpty())
        return {};

    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    const QString text = getText();
    auto metaInfo = UnicodeFonts::getTextMetaInfo(text, !record->mFacets.empty());
    metaInfo.setHasFullHtml(mustShowBridgyOriginalText(*record));

    return metaInfo;
}

NamedLink::List Post::getDraftEmbeddedLinks() const
{
    if (!mPost)
        return {};

    NamedLink::List embeddedLinks;

    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
    {
        const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
        const ATProto::XJsonObject xjson(record->mJson);
        auto draftLinks = xjson.getOptionalObject<Draft::EmbeddedLinks>(Lexicon::DRAFT_EMBBEDED_LINKS_FIELD);

        if (draftLinks)
        {
            embeddedLinks.reserve(draftLinks->mEmbeddedLinks.size());

            for (const auto& link : draftLinks->mEmbeddedLinks)
                embeddedLinks.push_back(*link);
        }
    }

    return embeddedLinks;
}

NamedLink::List Post::getEmbeddedLinks() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    const auto facets = ATProto::RichTextMaster::getEmbeddedLinks(record->mText, record->mFacets);
    return NamedLink::fromFacetList(facets);
}

BasicProfile Post::getAuthor() const
{
    return mPost ? BasicProfile(mPost->mAuthor) : BasicProfile();
}

QDateTime Post::getIndexedAt() const
{
    if (mOverrideIndexedAt.isValid())
        return mOverrideIndexedAt;

    if (!mPost)
        return {};

    // NOTE: the createdAt timestamp is not reliable as clients can put in a local timestamp
    // without timezone (seen in feeds)
    return mPost->mIndexedAt;
}

QDateTime Post::getEditedAt() const
{
    if (!mPost)
        return {};

    if (mEditedAt)
        return *mEditedAt;

    return mPost->mEditedAt.value_or(QDateTime{});
}

bool Post::canCorrectEdit() const
{
    if (!mPost)
        return false;

    // Can only correct once
    if (mPost->mEditedAt)
        return false;

    return ((QDateTime::currentDateTime() - getIndexedAt()) / 1ms < PostUtils::CORRECTION_EDIT_INTERVAL_MS);
}

QDateTime Post::getTimelineTimestamp() const
{
    if (!mTimelineTimestamp.isNull())
        return mTimelineTimestamp;

    if (!mReplyRefTimestamp.isNull())
        return mReplyRefTimestamp;

    if (isRepost())
        return getRepostTimestamp();

    return getIndexedAt();
}

QDateTime Post::getRepostTimestamp() const
{
    if (isRepost())
        return std::get<ATProto::AppBskyFeed::ReasonRepost::SharedPtr>(*mFeedViewPost->mReason)->mIndexedAt;

    return {};
}

bool Post::isRepost() const
{
    return mFeedViewPost && mFeedViewPost->mReason && ATProto::holdsNonNull<ATProto::AppBskyFeed::ReasonRepost::SharedPtr>(*mFeedViewPost->mReason);
}

std::optional<BasicProfile> Post::getRepostedBy() const
{
    if (!isRepost())
        return {};

    return BasicProfile(std::get<ATProto::AppBskyFeed::ReasonRepost::SharedPtr>(*mFeedViewPost->mReason)->mBy);
}

QString Post::getReasonRepostUri() const
{
    if (!isRepost())
        return {};

    return std::get<ATProto::AppBskyFeed::ReasonRepost::SharedPtr>(*mFeedViewPost->mReason)->mUri.value_or("");
}

QString Post::getReasonRepostCid() const
{
    if (!isRepost())
        return {};

    return std::get<ATProto::AppBskyFeed::ReasonRepost::SharedPtr>(*mFeedViewPost->mReason)->mCid.value_or("");
}

bool Post::isReply() const
{
    if (mOverrideIsReply)
        return *mOverrideIsReply;

    if (mFeedViewPost && mFeedViewPost->mReply)
        return true;

    if (!mPost)
        return false;

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return false;

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    return record->mReply.get();
}


std::optional<PostReplyRef> Post::getViewPostReplyRef() const
{
    if (!mFeedViewPost || !mFeedViewPost->mReply)
        return {};

    const auto& reply = *mFeedViewPost->mReply;
    PostReplyRef replyRef;
    replyRef.mRoot = Post::createPost(reply.mRoot);
    replyRef.mParent = Post::createPost(reply.mParent);

    // Set the reference timestamp to the timestap of this reply post.
    // They show up together with this reply post.
    replyRef.mRoot.mReplyRefTimestamp = getTimelineTimestamp();
    replyRef.mParent.mReplyRefTimestamp = getTimelineTimestamp();

    if (mFeedViewPost->mOpThreadPostCount)
    {
        replyRef.mRoot.setThreadPostCount(mFeedViewPost->mOpThreadPostCount.value());
        replyRef.mParent.setThreadPostCount(mFeedViewPost->mOpThreadPostCount.value());
    }

    if (mFeedViewPost->mOpThreadPostIndex)
    {
        replyRef.mRoot.setThreadPostIndex(1);
        replyRef.mParent.setThreadPostIndex(mFeedViewPost->mOpThreadPostIndex.value() - 1);
    }

    return replyRef;
}

std::optional<BasicProfile> Post::getReplyToAuthor() const
{
    if (mReplyToAuthor)
        return mReplyToAuthor;

    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent))
        {
            const auto postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent);
            return BasicProfile(postView->mAuthor);
        }
        else
        {
            return {};
        }
    }

    const auto did = getReplyToAuthorDid();
    if (did.isEmpty())
        return {};

    auto* author = AuthorCache::instance().get(did);
    if (!author)
        return {};

    const_cast<Post*>(this)->setReplyToAuthor(*author);
    return mReplyToAuthor;
}

ATProto::ComATProtoRepo::StrongRef::SharedPtr Post::getReplyToRef() const
{
    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent))
        {
            const auto& postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent);
            auto ref = std::make_shared<ATProto::ComATProtoRepo::StrongRef>();
            ref->mCid = postView->mCid;
            ref->mUri = postView->mUri;
            return ref;
        }
    }

    if (!mPost)
        return nullptr;

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return nullptr;

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

    if (!record->mReply)
        return nullptr;

    return std::make_shared<ATProto::ComATProtoRepo::StrongRef>(*record->mReply->mParent);
}

QString Post::getReplyToCid() const
{
    const auto& ref = getReplyToRef();
    return ref ? ref->mCid : QString();
}

QString Post::getReplyToUri() const
{
    const auto& ref = getReplyToRef();
    return ref ? ref->mUri : QString();
}

QString Post::getReplyToAuthorDid() const
{
    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent))
        {
            const auto postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mParent);
            return postView->mAuthor->mDid;
        }
        else
        {
            return {};
        }
    }

    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

    if (!record->mReply)
        return {};

    const auto& uri = record->mReply->mParent->mUri;
    return PostUtils::extractDidFromUri(uri);
}

QString Post::getReplyRootAuthorDid() const
{
    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot))
        {
            const auto postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot);
            return postView->mAuthor->mDid;
        }
        else
        {
            return {};
        }
    }

    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

    if (!record->mReply)
        return {};

    const auto& uri = record->mReply->mRoot->mUri;
    return PostUtils::extractDidFromUri(uri);
}

ATProto::ComATProtoRepo::StrongRef::SharedPtr Post::getReplyRootRef() const
{
    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot))
        {
            const auto& postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot);
            auto ref = std::make_shared<ATProto::ComATProtoRepo::StrongRef>();
            ref->mCid = postView->mCid;
            ref->mUri = postView->mUri;
            return ref;
        }
    }

    if (!mPost)
        return nullptr;

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return nullptr;

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);

    if (!record->mReply)
        return nullptr;

    return std::make_shared<ATProto::ComATProtoRepo::StrongRef>(*record->mReply->mRoot);
}

QString Post::getReplyRootCid() const
{
    const auto& ref = getReplyRootRef();
    return ref ? ref->mCid : QString();
}

QString Post::getReplyRootUri() const
{
    const auto& ref = getReplyRootRef();
    return ref ? ref->mUri : QString();
}

QString Post::getFeedContext() const
{
    if (!mFeedViewPost)
        return {};

    return mFeedViewPost->mFeedContext.value_or(QString{});
}

bool Post::hasUnknownEmbed() const
{
    return mPost && mPost->mEmbed && ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(*mPost->mEmbed);
}

QString Post::getUnknownEmbedType() const
{
    if (!hasUnknownEmbed())
        return {};

    const auto embed = std::get<ATProto::UnknownVariant::SharedPtr>(*mPost->mEmbed);
    return embed->mType;
}

bool Post::hasEditedAltText(int index) const
{
    if (index < 0 || index > (int)mEditedAltTexts.size() - 1)
        return false;

    return mEditedAltTexts[index];
}

QList<ImageView> Post::getImages() const
{
    if (!mPost || !mPost->mEmbed)
        return {};
    
    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(*mPost->mEmbed))
    {
        // Images
        const auto& imagesView = std::get<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(*mPost->mEmbed);
        QList<ImageView> images;

        for (int i = 0; i < (int)imagesView->mImages.size(); ++i)
        {
            const auto& img = imagesView->mImages[i];
            ImageView view(img);
            view.setEditedAltText(hasEditedAltText(i));
            images.push_back(view);
        }

        // Update alt text when locally edited
        if (mEditedPost && mEditedPost->mEmbed &&
            ATProto::holdsNonNull<ATProto::AppBskyEmbed::Images::SharedPtr>(*mEditedPost->mEmbed))
        {
            const auto& editedImages = std::get<ATProto::AppBskyEmbed::Images::SharedPtr>(*mEditedPost->mEmbed);

            if ((int)editedImages->mImages.size() == images.size())
            {
                for (int i = 0; i < images.size(); ++i)
                    images[i].setAlt(editedImages->mImages[i]->mAlt);
            }
            else
            {
                qWarning() << "Edited images mismatch";
            }
        }

        return images;
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(*mPost->mEmbed))
    {
        // Gallery images
        const auto& galleryView = std::get<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(*mPost->mEmbed);
        QList<ImageView> images;

        for (int i = 0; i < (int)galleryView->mItems.size(); ++i)
        {
            const auto& item = galleryView->mItems[i];
            const auto* image = std::get_if<ATProto::AppBskyEmbed::GalleryViewImage::SharedPtr>(&item);

            if (image)
            {
                ImageView view(*image);
                view.setEditedAltText(hasEditedAltText(i));
                images.push_back(view);
            }
        }

        // Update alt text when locally edited
        if (mEditedPost && mEditedPost->mEmbed &&
            ATProto::holdsNonNull<ATProto::AppBskyEmbed::Gallery::SharedPtr>(*mEditedPost->mEmbed))
        {
            const auto& editedGallery = std::get<ATProto::AppBskyEmbed::Gallery::SharedPtr>(*mEditedPost->mEmbed);
            ATProto::AppBskyEmbed::GalleryImage::List editedImages;

            for (const auto& item : editedGallery->mItems)
            {
                if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryImage::SharedPtr>(item))
                    editedImages.push_back(std::get<ATProto::AppBskyEmbed::GalleryImage::SharedPtr>(item));
            }

            if ((int)editedImages.size() == images.size())
            {
                for (int i = 0; i < images.size(); ++i)
                    images[i].setAlt(editedImages[i]->mAlt);
            }
            else
            {
                qWarning() << "Edited gallery images mismatch";
            }
        }

        return images;
    }

    return {};
}

QList<ImageView> Post::getImagesIncludingRecordWithMedia() const
{
    auto images = getImages();

    if (!images.empty())
        return images;

    auto recordWithMedia = getRecordWithMediaView();

    if (!recordWithMedia)
        return {};

    return recordWithMedia->getImages();
}

bool Post::hasImages(bool includingRecordWithMedia) const
{
    if (!mPost || !mPost->mEmbed)
        return false;

    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(*mPost->mEmbed) ||
        ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(*mPost->mEmbed))
    {
        return true;
    }

    if (!includingRecordWithMedia)
        return false;

    const auto record = getRecordWithMediaView();
    return record ? record->hasImages() : false;
}

QList<ImageView> Post::getDraftImages() const
{
    if (!mPost || !mPost->mEmbed)
        return {};

    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(*mPost->mEmbed))
    {
        const auto& imagesView = std::get<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(*mPost->mEmbed);
        QList<ImageView> images;

        for (const auto& img : imagesView->mImages)
        {
            ImageView view(img);
            const ATProto::XJsonObject xjson(img->mJson);
            const QString memeTopText = xjson.getOptionalString(Lexicon::DRAFT_MEME_TOP_TEXT_FIELD, "");
            const QString memeBottomText = xjson.getOptionalString(Lexicon::DRAFT_MEME_BOTTOM_TEXT_FIELD, "");
            view.setMemeTopText(memeTopText);
            view.setMemeBottomText(memeBottomText);
            images.push_back(view);
        }

        return images;
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(*mPost->mEmbed))
    {
        const auto& galleryView = std::get<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(*mPost->mEmbed);
        QList<ImageView> images;

        for (const auto& item : galleryView->mItems)
        {
            const auto* image = std::get_if<ATProto::AppBskyEmbed::GalleryViewImage::SharedPtr>(&item);

            if (!image)
                continue;

            ImageView view(*image);
            const ATProto::XJsonObject xjson((*image)->mJson);
            const QString memeTopText = xjson.getOptionalString(Lexicon::DRAFT_MEME_TOP_TEXT_FIELD, "");
            const QString memeBottomText = xjson.getOptionalString(Lexicon::DRAFT_MEME_BOTTOM_TEXT_FIELD, "");
            view.setMemeTopText(memeTopText);
            view.setMemeBottomText(memeBottomText);
            images.push_back(view);
        }

        return images;
    }

    return {};
}

VideoView::Ptr Post::getVideoView() const
{
    if (!mPost)
        return {};

    if (!mPost->mEmbed || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::VideoView::SharedPtr>(*mPost->mEmbed))
        return {};

    const auto& video = std::get<ATProto::AppBskyEmbed::VideoView::SharedPtr>(*mPost->mEmbed);
    auto view = std::make_unique<VideoView>(video);
    view->setEditedAltText(hasEditedAltText(0));

    // Update alt text when locally edited
    if (mEditedPost && mEditedPost->mEmbed &&
        ATProto::holdsNonNull<ATProto::AppBskyEmbed::Video::SharedPtr>(*mEditedPost->mEmbed))
    {
        auto video = std::get<ATProto::AppBskyEmbed::Video::SharedPtr>(*mEditedPost->mEmbed);
        view->setAlt(video->mAlt.value_or(""));
    }

    return view;
}

VideoView::Ptr Post::getVideoViewIncludingRecordWithMedia() const
{
    auto video = getVideoView();

    if (video)
        return video;

    auto recordWithMedia = getRecordWithMediaView();

    if (!recordWithMedia)
        return nullptr;

    return recordWithMedia->getVideoView();
}

bool Post::hasVideo(bool includingRecordWithMedia) const
{
    if (!mPost || !mPost->mEmbed)
        return false;

    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::VideoView::SharedPtr>(*mPost->mEmbed))
        return true;

    if (!includingRecordWithMedia)
        return false;

    const auto record = getRecordWithMediaView();
    return record ? record->hasVideo() : false;
}

VideoView::Ptr Post::getDraftVideoView() const
{
    auto videoView = getVideoView();

    if (!videoView)
        return {};

    const auto& atProtoView = videoView->getATProtoView();

    if (!atProtoView)
        return {};

    const ATProto::XJsonObject xjson(atProtoView->mJson);
    const int startMs = xjson.getOptionalInt(Lexicon::DRAFT_VIDEO_START_MS_FIELD, 0);
    const int endMs = xjson.getOptionalInt(Lexicon::DRAFT_VIDEO_END_MS_FIELD, 0);
    const bool removeAudio = xjson.getOptionalBool(Lexicon::DRAFT_VIDEO_REMOVE_AUDIO_FIELD, false);
    const int newHeight = xjson.getOptionalInt(Lexicon::DRAFT_VIDEO_NEW_HEIGHT_FIELD, 0);
    videoView->setStartMs(startMs);
    videoView->setEndMs(endMs);
    videoView->setRemoveAudio(removeAudio);
    videoView->setNewHeight(newHeight);

    return videoView;
}

ExternalView::Ptr Post::getExternalView() const
{
    if (!mPost)
        return {};
    
    if (!mPost->mEmbed || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::ExternalView::SharedPtr>(*mPost->mEmbed))
        return {};

    ATProto::ComATProtoRepo::StrongRef::SharedPtr tileRef;

    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
    {
        const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
        const auto external = getPostExternal(*record);

        if (external)
            tileRef = external->mExternal->mTile;
    }

    const auto& external = std::get<ATProto::AppBskyEmbed::ExternalView::SharedPtr>(*mPost->mEmbed)->mExternal;
    const QString tileUri = tileRef ? tileRef->mUri : LinkUtils::isWebTileLink(external->mUri).toString();
    return std::make_unique<ExternalView>(external, mAtmoRsvpEventRecord, tileUri);
}

bool Post::hasExternal() const
{
    return mPost && mPost->mEmbed && ATProto::holdsNonNull<ATProto::AppBskyEmbed::ExternalView::SharedPtr>(*mPost->mEmbed);
}

RecordView::Ptr Post::getRecordView() const
{
    if (!mPost)
        return {};
    
    if (!mPost->mEmbed || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordView::SharedPtr>(*mPost->mEmbed))
        return {};

    const auto& recordView = std::get<ATProto::AppBskyEmbed::RecordView::SharedPtr>(*mPost->mEmbed);
    return std::make_unique<RecordView>(*recordView, mAtmoRsvpEventRecord);
}

RecordWithMediaView::Ptr Post::getRecordWithMediaView() const
{
    if (!mPost)
        return {};
    
    if (!mPost->mEmbed || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordWithMediaView::SharedPtr>(*mPost->mEmbed))
        return {};

    ATProto::ComATProtoRepo::StrongRef::SharedPtr tileRef;

    if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
    {
        const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
        const auto external = getPostExternal(*record);

        if (external)
            tileRef = external->mExternal->mTile;
    }

    const auto& recordView = std::get<ATProto::AppBskyEmbed::RecordWithMediaView::SharedPtr>(*mPost->mEmbed);
    const QString tileUri = tileRef ? tileRef->mUri : "";
    auto recordWithMediaView = std::make_unique<RecordWithMediaView>(recordView, mAtmoRsvpEventRecord, tileUri);
    recordWithMediaView->setEditedAltTexts(mEditedAltTexts);

    if (mEditedPost && mEditedPost->mEmbed &&
        ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordWithMedia::SharedPtr>(*mEditedPost->mEmbed))
    {
        auto editedRecord = std::get<ATProto::AppBskyEmbed::RecordWithMedia::SharedPtr>(*mEditedPost->mEmbed);
        recordWithMediaView->setEditedRecord(editedRecord);
    }

    return recordWithMediaView;
}

RecordView::SharedPtr Post::getRecordViewFromRecordOrRecordWithMedia() const
{
    auto recordView = getRecordView();

    if (recordView)
        return recordView;

    auto recordWithMediaView = getRecordWithMediaView();

    if (!recordWithMediaView)
        return {};

    return recordWithMediaView->getRecordPtr();
}

bool Post::isQuotePost() const
{
    if (!mPost)
        return {};

    if (!mPost->mEmbed)
        return {};

    return ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordView::SharedPtr>(*mPost->mEmbed) ||
           ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordWithMediaView::SharedPtr>(*mPost->mEmbed);
}

int Post::getReplyCount() const
{
    if (mOverrideReplyCount)
        return *mOverrideReplyCount;

    return mPost ? mPost->mReplyCount : 0;
}

int Post::getRepostCount() const
{
    if (mOverrideRepostCount)
        return *mOverrideRepostCount;

    return mPost ? mPost->mRepostCount : 0;
}

int Post::getLikeCount() const
{
    if (mOverrideLikeCount)
        return *mOverrideLikeCount;

    return mPost ? mPost->mLikeCount : 0;
}

int Post::getQuoteCount() const
{
    if (mOverrideQuoteCount)
        return *mOverrideQuoteCount;

    return mPost ? mPost->mQuoteCount : 0;
}

QString Post::getRepostUri() const
{
    if (!mOverrideRepostUri.isEmpty())
        return mOverrideRepostUri;

    if (!mPost || !mPost->mViewer)
        return {};

    const auto& repost = mPost->mViewer->mRepost;
    return repost ? *repost : QString();
}

QString Post::getLikeUri() const
{
    if (!mOverrideLikeUri.isEmpty())
        return mOverrideLikeUri;

    if (!mPost || !mPost->mViewer)
        return {};

    const auto& like = mPost->mViewer->mLike;
    return like ? *like : QString();
}

bool Post::isBookmarked() const
{
    if (mOverrideIsBookmarked)
        return *mOverrideIsBookmarked;

    if (!mPost || !mPost->mViewer)
        return mIsBookmarked;

    return mPost->mViewer->mBookmarked;
}

bool Post::isThreadMuted() const
{
    if (mOverrideThreadMuted)
        return *mOverrideThreadMuted;

    if (!mPost || !mPost->mViewer)
        return false;

    return mPost->mViewer->mThreadMuted;
}

bool Post::isReplyDisabled() const
{
    if (mOverrideReplyDisabled)
        return *mOverrideReplyDisabled;

    if (!mPost || !mPost->mViewer)
        return false;

    return mPost->mViewer->mReplyDisabled;
}

bool Post::isEmbeddingDisabled() const
{
    if (mOverrideEmbeddingDisabled)
        return *mOverrideEmbeddingDisabled;

    if (!mPost || !mPost->mViewer)
        return false;

    return mPost->mViewer->mEmbeddingDisabled;
}

bool Post::isViewerStatePinned() const
{
    if (!mPost || !mPost->mViewer)
        return false;

    return mPost->mViewer->mPinned;
}

ATProto::AppBskyFeed::ThreadgateView::SharedPtr Post::getThreadgateView() const
{
    if (mThreadgateView)
        return mThreadgateView;

    if (mPost && mPost->mThreadgate)
        return mPost->mThreadgate;

    if (mFeedViewPost && mFeedViewPost->mReply)
    {
        if (ATProto::holdsNonNull<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot))
        {
            const auto& postView = std::get<ATProto::AppBskyFeed::PostView::SharedPtr>(mFeedViewPost->mReply->mRoot);

            if (postView->mThreadgate)
                return postView->mThreadgate;
        }
    }

    return nullptr;
}

QString Post::getThreadgateUri() const
{
    auto threadgate = getThreadgateView();

    if (threadgate && threadgate->mUri)
        return *threadgate->mUri;

    return {};
}

QEnums::ReplyRestriction Post::makeReplyRestriction(bool allowMention, bool allowFollower, bool allowFollowing, const bool allowList, bool allowNobody)
{
    if (allowNobody)
        return QEnums::REPLY_RESTRICTION_NOBODY;

    int restriction = QEnums::REPLY_RESTRICTION_NONE;

    if (allowMention)
        restriction |= QEnums::REPLY_RESTRICTION_MENTIONED;

    if (allowFollower)
        restriction |= QEnums::REPLY_RESTRICTION_FOLLOWER;

    if (allowFollowing)
        restriction |= QEnums::REPLY_RESTRICTION_FOLLOWING;

    if (allowList)
        restriction |= QEnums::REPLY_RESTRICTION_LIST;

    return (QEnums::ReplyRestriction)restriction;
}

QEnums::ReplyRestriction Post::getReplyRestriction() const
{
    auto threadgateView = getThreadgateView();

    if (!threadgateView || !threadgateView->mRecord)
        return QEnums::REPLY_RESTRICTION_NONE;

    const auto& threadgate = threadgateView->mRecord;
    return makeReplyRestriction(threadgate->mRules.mAllowMention,
                                threadgate->mRules.mAllowFollower,
                                threadgate->mRules.mAllowFollowing,
                                !threadgate->mRules.mAllowList.empty(),
                                threadgate->mRules.mAllowNobody);
}

ListViewBasicList Post::getReplyRestrictionLists() const
{
    auto threadgateView = getThreadgateView();

    if (!threadgateView)
        return {};

    ListViewBasicList lists;

    for (const auto& l : threadgateView->mLists)
    {
        ListViewBasic view(l->mUri, l->mCid, l->mName, l->mPurpose, l->mAvatar.value_or(""));
        lists.append(view);
    }

    return lists;
}

QStringList Post::getHiddenReplies() const
{
    auto threadgateView = getThreadgateView();

    if (!threadgateView || !threadgateView->mRecord)
        return {};

    QStringList hiddenReplies(threadgateView->mRecord->mHiddenReplies.begin(), threadgateView->mRecord->mHiddenReplies.end());
    return hiddenReplies;
}

bool Post::isHiddenReply() const
{
    auto threadgateView = getThreadgateView();

    if (!threadgateView || !threadgateView->mRecord)
        return false;

    return threadgateView->mRecord->mHiddenReplies.contains(getUri());
}

const std::vector<ATProto::ComATProtoLabel::Label::SharedPtr>& Post::getLabels() const
{
    static const std::vector<ATProto::ComATProtoLabel::Label::SharedPtr> NO_LABELS;
    return mPost ? mPost->mLabels : NO_LABELS;
}

const ContentLabelList& Post::getLabelsIncludingAuthorLabels() const
{
    if (mLabelsIncludingAuthorLabels)
        return *mLabelsIncludingAuthorLabels;

    const auto& author = getAuthor();
    ContentLabelList contentLabels = author.getContentLabels();
    ContentFilter::addContentLabels(contentLabels, getLabels());
    const_cast<Post*>(this)->mLabelsIncludingAuthorLabels = contentLabels;
    return *mLabelsIncludingAuthorLabels;
}

const LanguageList& Post::getLanguages() const
{
    if (!mLanguages.empty())
        return mLanguages;

    if (!mPost)
        return mLanguages;

    ATProto::AppBskyFeed::Record::Post::SharedPtr record;

    if (mEditedPost)
        record = mEditedPost;
    else if (ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    else
        return mLanguages;

    Q_ASSERT(record);

    const_cast<Post*>(this)->mLanguages = LanguageUtils::getLanguages(record->mLanguages);
    return mLanguages;
}

const Language* Post::getFirstLanguage() const
{
    const auto& languageList = getLanguages();
    return !languageList.empty() ? &languageList.first() : nullptr;
}

bool Post::hasLanguage() const
{
    return !getLanguages().empty();
}

QString Post::identifyLanguage(bool autoIdentify) const
{
    if (isPlaceHolder())
        return {};

    auto& cache = PostLanguageCache::instance();
    auto* languageInfo = cache.getLanguageInfo(getUri());

    if (languageInfo)
        return languageInfo->mFromLanguageCode;

    if (autoIdentify)
        cache.putPost(*this);

    auto* language = getFirstLanguage();
    return language ? language->getShortCode() : QString{};
}

QStringList Post::getMentionDids() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    return ATProto::RichTextMaster::getFacetMentionDids(*record);
}

std::vector<QString> Post::getHashtags() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    const auto tags = ATProto::RichTextMaster::getFacetTags(*record);
    std::vector<QString> hashtags;
    hashtags.reserve(tags.size());

    for (const auto& tag : tags)
    {
        if (!tag.startsWith('$'))
            hashtags.push_back(tag);
    }

    return hashtags;
}

std::vector<QString> Post::getCashtags() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    const auto tags = ATProto::RichTextMaster::getFacetTags(*record);
    std::vector<QString> cashtags;
    cashtags.reserve(tags.size());

    for (const auto& tag : tags)
    {
        if (tag.startsWith('$'))
            cashtags.push_back(tag);
    }

    return cashtags;
}

std::vector<QString> Post::getAllTags() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    const auto tags = ATProto::RichTextMaster::getFacetTags(*record);
    return tags;
}

std::vector<QString> Post::getWebLinks() const
{
    if (!mPost)
        return {};

    if (!ATProto::holdsNonNull<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord))
        return {};

    const auto& record = std::get<ATProto::AppBskyFeed::Record::Post::SharedPtr>(mPost->mRecord);
    auto links = ATProto::RichTextMaster::getFacetLinks(*record);

    const auto externalView = getExternalView();

    if (externalView)
    {
        const auto uri = externalView->getUri();

        if (!uri.isEmpty())
            links.push_back(uri);
    }

    return links;
}

bool Post::isPinned() const
{
    if (mPinned)
        return true;

    return mFeedViewPost && mFeedViewPost->mReason && ATProto::holdsNonNull<ATProto::AppBskyFeed::ReasonPin::SharedPtr>(*mFeedViewPost->mReason);
}

bool Post::skipChronoCheck() const
{
    // In feeds created with Bluesky Feed Creator promo posts are injected having an old date.
    // These break chronological order.
    static const QString BLUESKY_FEED_CREATOR_PROMO_DID("did:plc:uxaeytkt26skhskl2t4dfb2e");

    // A feed may have a pinned post at the start which is not part of its
    // chronological content.
    return isPlaceHolder() || isPinned() || getAuthorDid() == BLUESKY_FEED_CREATOR_PROMO_DID;
}

int Post::getThreadPostCount() const
{
    if (mThreadPostCount > 0)
        return mThreadPostCount;

    if (!mFeedViewPost)
        return 0;

    return mFeedViewPost->mOpThreadPostCount.value_or(0);
}

int Post::getThreadPostIndex() const
{
    if (mThreadPostIndex > 0)
        return mThreadPostIndex;

    if (!mFeedViewPost)
        return 0;

    return mFeedViewPost->mOpThreadPostIndex.value_or(0);
}

QEnums::TripleBool Post::isThread(bool forceCheck) const
{
    if (isPlaceHolder())
        return QEnums::TRIPLE_BOOL_NO;

    if (isReply())
        return QEnums::TRIPLE_BOOL_NO;

    if (getThreadPostIndex() == 1)
        return QEnums::TRIPLE_BOOL_YES;

    if (getIndexedAt().date() > DATE_OP_THREAD_COUNT_GUARANTEED && !forceCheck)
        return QEnums::TRIPLE_BOOL_NO;

    const bool* isThread = PostThreadCache::instance().getIsThread(getUri());

    if (isThread == nullptr)
    {
        const QString text = getText();
        if (text.contains(UnicodeFonts::THREAD_SYMBOL))
        {
            // If the text contains the thread symbol we assume it is a thread.
            // Technically this may not be true, but for our use (display the symbol for
            // threads) it is good enough.
            PostThreadCache::instance().put(getUri(), true);
            return QEnums::TRIPLE_BOOL_YES;
        }

        return QEnums::TRIPLE_BOOL_UNKNOWN;
    }

    return *isThread ? QEnums::TRIPLE_BOOL_YES : QEnums::TRIPLE_BOOL_NO;
}

bool Post::isThreadReply() const
{
    if (getThreadPostIndex() > 1)
        return true;

    const QString did = getAuthorDid();

    // NOTE: this is not fool proof as there could be replies from other authors
    // between the root and the parent of this post.
    return isReply() && did == getReplyToAuthorDid() && did == getReplyRootAuthorDid();
}

void Post::setEditedPost(const ATProto::AppBskyFeed::Record::Post::SharedPtr& editedPost,
                         const QString editedCid,
                         const std::optional<QDateTime>& editedAt)
{
    qDebug() << "Set edited:" << editedAt << "text:" << editedPost->mText << "old:" << getText();
    mEditedAt = editedAt;
    mEditedCid = editedCid;
    mEditedPost = editedPost;

    // Will be recomputed when languages are retrieved
    mLanguages = {};
    auto& cache = PostLanguageCache::instance();
    cache.remove(getUri());
}

QJsonObject Post::toJson() const
{
    QJsonObject json;

    if (mFeedViewPost)
        json.insert("feedViewPost", mFeedViewPost->toJson());
    else if (mPost)
        json.insert("post", mPost->toJson());

    if (mGapId)
        json.insert("gapId", mGapId);
    if (!mGapCursor.isEmpty())
        json.insert("gapCursor", mGapCursor);
    if (mEndOfFeed)
        json.insert("endOfFeed", mEndOfFeed);
    if (mPostType != QEnums::POST_STANDALONE)
        json.insert("postType", QEnums::postTypeToString(mPostType));
    if (mFoldedPostType != QEnums::FOLDED_POST_NONE)
        json.insert("foldedPostType", QEnums::foldedPostTypeToString(mFoldedPostType));
    if (mThreadIndentLevel)
        json.insert("threadIndentLevel", mThreadIndentLevel);
    if (!mReplyRefTimestamp.isNull())
        json.insert("replyRefTimestamp", mReplyRefTimestamp.toUTC().toString(Qt::ISODateWithMs));
    if (mReplyToAuthor && mReplyToAuthor->getProfileBasicView())
        json.insert("replyToAuthor", mReplyToAuthor->getProfileBasicView()->toJson());
    if (mParentInThread)
        json.insert("parentInThread", mParentInThread);
    if (mBlocked)
        json.insert("blocked", mBlocked);
    if (mNotFound)
        json.insert("notFound", mNotFound);
    if (mNotSupported)
        json.insert("notSupported", mNotSupported);
    if (!mUnsupportedType.isEmpty())
        json.insert("unsupportedType", mUnsupportedType);
    ATProto::XJsonObject::insertOptionalJsonObject<ATProto::AppBskyFeed::ThreadgateView>(json, "threadgateView", mThreadgateView);

    return json;
}

Post Post::fromJson(const QJsonObject& json)
{
    Post post;

    const ATProto::XJsonObject xjson(json);
    auto feedViewPost = xjson.getOptionalObject<ATProto::AppBskyFeed::FeedViewPost>("feedViewPost");

    if (feedViewPost)
    {
        post = Post(feedViewPost);
    }
    else
    {
        auto postView = xjson.getOptionalObject<ATProto::AppBskyFeed::PostView>("post");

        if (postView)
            post = Post(postView);
    }

    post.mGapId = xjson.getOptionalInt("gapId", 0);
    post.mGapCursor = xjson.getOptionalString("gapCursor", {});
    post.mEndOfFeed = xjson.getOptionalBool("endOfFeed", false);
    post.mPostType = QEnums::stringToPostType(xjson.getOptionalString("postType", "standalone"));
    post.mFoldedPostType = QEnums::stringToFoldedPostType(xjson.getOptionalString("foldedPostType", "none"));
    post.mThreadIndentLevel = xjson.getOptionalInt("threadIndentLevel", 0);
    post.mReplyRefTimestamp = xjson.getOptionalDateTime("replyRefTImestamp", {});
    auto profileBasicView = xjson.getOptionalObject<ATProto::AppBskyActor::ProfileViewBasic>("replyToAuthor");

    if (profileBasicView)
        post.mReplyToAuthor = BasicProfile(profileBasicView);

    post.mParentInThread = xjson.getOptionalBool("parentInThread", false);
    post.mBlocked = xjson.getOptionalBool("blocked", false);
    post.mNotFound = xjson.getOptionalBool("notFound", false);
    post.mNotSupported = xjson.getOptionalBool("notSupported", false);
    post.mUnsupportedType = xjson.getOptionalString("unsupportedType", {});
    post.mThreadgateView = xjson.getOptionalObject<ATProto::AppBskyFeed::ThreadgateView>("threadgateView");

    return post;
}

}
