// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "post_edit_history.h"

namespace Skywalker {

PostEditHistory::PostEditHistory(AbstractPostFeedModel& postFeedModel) :
    mPostFeedModel(postFeedModel)
{
}

static std::vector<bool> markEditedAltTextImages(const QList<ImageView>& editedImages, const QList<ImageView>& origImages)
{
    if (editedImages.size() != origImages.size())
    {
        qWarning() << "Number of images should be equals";
        return {};
    }

    if (editedImages.empty())
        return {};

    std::vector<bool> changedAltTexts;
    changedAltTexts.resize(editedImages.size(), false);

    for (int imgIdx = 0; imgIdx < editedImages.size(); ++imgIdx)
        changedAltTexts[imgIdx] = (editedImages[imgIdx].getAlt() != origImages[imgIdx].getAlt());

    return changedAltTexts;
}

static bool markEditedAltTextImages(Post& editedPost, const Post& origPost)
{
    const auto editedImages = editedPost.getImages();
    const auto origImages = origPost.getImages();
    const auto changedAltTexts = markEditedAltTextImages(editedImages, origImages);

    if (changedAltTexts.empty())
        return false;

    editedPost.setEditedAltTexts(changedAltTexts);
    return true;
}

static bool markEditedAltTextRecordImages(Post& editedPost, const Post& origPost)
{
    const auto editedRecord = editedPost.getRecordWithMediaView();
    const auto origRecord = origPost.getRecordWithMediaView();

    if (!editedRecord || !origRecord)
        return false;

    const auto editedImages = editedRecord->getImages();
    const auto origImages = origRecord->getImages();
    const auto changedAltTexts = markEditedAltTextImages(editedImages, origImages);

    if (changedAltTexts.empty())
        return false;

    editedPost.setEditedAltTexts(changedAltTexts);
    return true;
}

static std::vector<bool> markEditedAltTextVideo(const VideoView* editedVideo, const VideoView* origVideo)
{
    if (!editedVideo || !origVideo)
        return {};

    std::vector<bool> changedAltTexts;
    changedAltTexts.push_back(editedVideo->getAlt() != origVideo->getAlt());
    return changedAltTexts;
}

static bool markEditedAltTextVideo(Post& editedPost, const Post& origPost)
{
    const auto editedVideo = editedPost.getVideoView();
    const auto origVideo = origPost.getVideoView();
    const auto changedAltTexts = markEditedAltTextVideo(editedVideo.get(), origVideo.get());

    if (changedAltTexts.empty())
        return false;

    editedPost.setEditedAltTexts(changedAltTexts);
    return true;
}

static bool markEditedAltTextRecordVideo(Post& editedPost, const Post& origPost)
{
    const auto editedRecord = editedPost.getRecordWithMediaView();
    const auto origRecord = origPost.getRecordWithMediaView();

    if (!editedRecord || !origRecord)
        return false;

    const auto editedVideo = editedRecord->getVideoView();
    const auto origVideo = origRecord->getVideoView();
    const auto changedAltTexts = markEditedAltTextVideo(editedVideo.get(), origVideo.get());

    if (changedAltTexts.empty())
        return false;

    editedPost.setEditedAltTexts(changedAltTexts);
    return true;
}

// NOTE: this only works for a post versions model
void PostEditHistory::markEditedAltTexts()
{
    qDebug() << "Mark edited alt texts";
    const int postCount = mPostFeedModel.rowCount();

    if (postCount < 2)
    {
        qDebug() << "No edited posts";
        return;
    }

    // The last post is the original post
    for (int i = 0; i < postCount - 1; ++i)
    {
        auto& editedPost = mPostFeedModel.getPost(i);
        const auto& origPost = mPostFeedModel.getPost(i + 1);

        if (markEditedAltTextImages(editedPost, origPost))
            continue;

        if (markEditedAltTextRecordImages(editedPost, origPost))
            continue;

        if (markEditedAltTextVideo(editedPost, origPost))
            continue;

        if (markEditedAltTextRecordVideo(editedPost, origPost))
            continue;
    }
}

}