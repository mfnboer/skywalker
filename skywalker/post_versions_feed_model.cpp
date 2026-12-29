// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "post_versions_feed_model.h"

namespace Skywalker {

PostVersionsFeedModel::PostVersionsFeedModel(const QString& feedName, const FeedVariant* feedVariant,
                                             const QString& userDid,
                                             const IListStore& feedHide,
                                             const IContentFilter& contentFilter,
                                             const IMatchWords& mutedWords,
                                             const FocusHashtags& focusHashtags,
                                             HashtagIndex& hashtags,
                                             const ATProto::UserPreferences& userPrefs,
                                             UserSettings& userSettings,
                                             FollowsActivityStore& followsActivityStore,
                                             ATProto::Client::SharedPtr bsky,
                                             QObject* parent) :
    PostFeedModel(feedName, feedVariant, userDid, feedHide, contentFilter, mutedWords,
                  focusHashtags, hashtags, userPrefs, userSettings, followsActivityStore, bsky,
                  parent)
{
    connect(postEditHistory(), &PostEditHistory::diffPostText, this, &PostVersionsFeedModel::processDiffPostText);
    connect(postEditHistory(), &PostEditHistory::diffImageAlt, this, &PostVersionsFeedModel::processDiffImageAlt);
    connect(postEditHistory(), &PostEditHistory::diffVideoAlt, this, &PostVersionsFeedModel::processDiffVideoAlt);
}

QVariant PostVersionsFeedModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= (int)mList.size())
        return {};

    const auto roleData = PostFeedModel::data(index, role);

    if (roleData.isNull())
        return roleData;

    switch (Role(role))
    {
    case Role::PostText:
        if (index.row() == 0)
        {
            if (mEditedPostDiffText)
                return *mEditedPostDiffText;

            diffPostText();
        }
        else if (index.row() == 1)
        {
            if (mOrigPostDiffText)
                return *mOrigPostDiffText;

            diffPostText();
        }

        return roleData;
    case Role::PostTextMetaInfo:
    {
        auto textMetaInfo = roleData.value<TextMetaInfo>();

        if (index.row() < 2)
            textMetaInfo.setHasFacets(true); // for highlight

        return QVariant::fromValue(textMetaInfo);
    }
    case Role::PostImages:
    {
        auto images = roleData.value<QList<ImageView>>();
        setImagesDiff(index.row(), images);
        return QVariant::fromValue(images);
    }
    case Role::PostVideo:
    {
        if (!roleData.isValid())
            return roleData;

        auto video = roleData.value<VideoView>();
        setVideoDiff(index.row(), video);
        return QVariant::fromValue(video);
    }
    case Role::PostRecordWithMedia:
    {
        if (!roleData.isValid())
            return roleData;

        auto recordWithMedia = roleData.value<RecordWithMediaView>();

        if (recordWithMedia.hasImages())
        {
            auto images = recordWithMedia.getImages();
            setImagesDiff(index.row(), images);
            recordWithMedia.setImages(images);
        }

        if (recordWithMedia.hasVideo())
        {
            auto video = recordWithMedia.getVideoView();
            setVideoDiff(index.row(), *video);
            recordWithMedia.setVideo(*video);
        }

        return QVariant::fromValue(recordWithMedia);
    }
    default:
        break;
    }

    return roleData;
}

void PostVersionsFeedModel::setImagesDiff(int index, QList<ImageView>& images) const
{
    if (index == 0)
    {
        for (int i = 0; i < images.size(); ++i)
        {
            auto& image = images[i];

            if (!image.hasEditedAltText())
                continue;

            if (mImageAltEditedDiff.contains(i))
                image.setHtmlAlt(mImageAltEditedDiff.at(i));
            else
                diffImageAlt(i);
        }
    }
    else if (index == 1)
    {
        for (int i = 0; i < images.size(); ++i)
        {
            auto& image = images[i];

            if (mImageAltOrigDiff.contains(i))
                image.setHtmlAlt(mImageAltOrigDiff.at(i));
        }
    }
}

void PostVersionsFeedModel::setVideoDiff(int index, VideoView& video) const
{
    if (index == 0)
    {
        if (mVideoAltEditedDiff)
            video.setHtmlAlt(*mVideoAltEditedDiff);
        else if (video.hasEditedAltText())
            diffVideoAlt();
    }
    else if (index == 1)
    {
        if (mVideoAltOrigDiff)
            video.setHtmlAlt(*mVideoAltOrigDiff);
    }
}

void PostVersionsFeedModel::diffPostText() const
{
    if (!mDiffInProgress)
    {
        auto* self = const_cast<PostVersionsFeedModel*>(this);
        self->mDiffInProgress = postEditHistory()->calcDiffPostText(mRemovedColor, mInsertedColor);
    }
}

void PostVersionsFeedModel::diffImageAlt(int imgIndex) const
{
    if (!mDiffInProgress)
    {
        auto* self = const_cast<PostVersionsFeedModel*>(this);
        self->mDiffInProgress = postEditHistory()->calcDiffImageAlt(imgIndex, mAltRemovedColor, mAltInsertedColor);
    }
}

void PostVersionsFeedModel::diffVideoAlt() const
{
    if (!mDiffInProgress)
    {
        auto* self = const_cast<PostVersionsFeedModel*>(this);
        self->mDiffInProgress = postEditHistory()->calcDiffVideoAlt(mAltRemovedColor, mAltInsertedColor);
    }
}

void PostVersionsFeedModel::processDiffPostText(QString orig, QString edited)
{
    mOrigPostDiffText = orig;
    mEditedPostDiffText = edited;
    mDiffInProgress = false;
    changeDataDiff();
}

void PostVersionsFeedModel::processDiffImageAlt(int imgIndex, QString orig, QString edited)
{
    mImageAltOrigDiff[imgIndex] = orig;
    mImageAltEditedDiff[imgIndex] = edited;
    mDiffInProgress = false;
    changeDataDiff();
}

void PostVersionsFeedModel::processDiffVideoAlt(QString orig, QString edited)
{
    mVideoAltOrigDiff = orig;
    mVideoAltEditedDiff = edited;
    mDiffInProgress = false;
    changeDataDiff();
}

void PostVersionsFeedModel::changeDataDiff()
{
    changeData({ int(Role::PostText), int(Role::PostImages), int(Role::PostVideo), int(Role::PostRecordWithMedia) });
}

PostEditHistory* PostVersionsFeedModel::postEditHistory() const
{
    if (!mPostEditHistory)
    {
        auto* self = const_cast<PostVersionsFeedModel*>(this);
        self->mPostEditHistory = std::make_unique<PostEditHistory>(*self);
    }

    return mPostEditHistory.get();
}

}