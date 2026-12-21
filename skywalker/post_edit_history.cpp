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

void PostEditHistory::markEditedAltText(Post& editedPost, const Post& origPost)
{
    if (markEditedAltTextImages(editedPost, origPost))
        return;

    if (markEditedAltTextRecordImages(editedPost, origPost))
        return;

    if (markEditedAltTextVideo(editedPost, origPost))
        return;

    markEditedAltTextRecordVideo(editedPost, origPost);
}

void PostEditHistory::markChangedLanguage(Post& editedPost, const Post& origPost)
{
    const auto& editedLanguages = editedPost.getLanguages();
    const auto& origLanguages = origPost.getLanguages();

    if (editedLanguages.size() != origLanguages.size())
    {
        editedPost.setEditedLanguage(true);
        return;
    }

    for (int i = 0; i < editedLanguages.size(); ++i)
    {
        const auto& editedLang = editedLanguages[i];
        const auto& origLang = origLanguages[i];

        if (editedLang.compare(origLang) != Language::Match::CODE)
        {
            editedPost.setEditedLanguage(true);
            return;
        }
    }
}

// NOTE: this only works for a post versions model
void PostEditHistory::markEditedElements()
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
        markEditedAltText(editedPost, origPost);
        markChangedLanguage(editedPost, origPost);
    }
}

}