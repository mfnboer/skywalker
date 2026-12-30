// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "post_edit_history.h"
#include <QtConcurrentRun>

namespace Skywalker {

PostEditHistory::PostEditHistory(AbstractPostFeedModel& postFeedModel, QObject* parent) :
    QObject(parent),
    mPostFeedModel(postFeedModel)
{
}

PostEditHistory::~PostEditHistory()
{
    if (mDiffWatcher && mDiffWatcher->isRunning())
        mDiffWatcher->cancel();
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

bool PostEditHistory::calcDiffPostText(const QString& removedColor, const QString& insertedColor)
{
    qDebug() << "Calc diff text";
    const int postCount = mPostFeedModel.rowCount();

    if (postCount < 2)
    {
        qDebug() << "No edited posts";
        return false;
    }

    if (mDiffWatcher)
    {
        qWarning() << "Diff already running";
        return false;
    }

    const auto& editedPost = mPostFeedModel.getPost(0);
    const auto& origPost = mPostFeedModel.getPost(1);
    const QString editedText = editedPost.getText();
    const QString origText = origPost.getText();

    mDiffWatcher = std::make_unique<QFutureWatcher<StringUtils::LcsIndexType>>(this);
    connect(mDiffWatcher.get(), &QFutureWatcher<StringUtils::LcsIndexType>::finished, this,
            [this, removedColor, insertedColor, origText, editedText]{
                auto lcs = mDiffWatcher->future().result();
                processDiffPostText(removedColor, insertedColor, origText, editedText, std::move(lcs));
            });
    QFuture<StringUtils::LcsIndexType> future = QtConcurrent::run(&StringUtils::longestCommonSequence, origText, editedText);
    mDiffWatcher->setFuture(future);

    return true;
}

void PostEditHistory::processDiffPostText(const QString& removedColor, const QString& insertedColor,
                                          const QString& origText, const QString& editedText,
                                          StringUtils::LcsIndexType lcs)
{
    auto [origDiff, editedDiff] = processDiffText(removedColor, insertedColor, origText, editedText, std::move(lcs));
    mDiffWatcher.reset();
    emit diffPostText(std::move(origDiff), std::move(editedDiff));
}

bool PostEditHistory::calcDiffImageAlt(int imgIndex, const QString& removedColor, const QString& insertedColor)
{
    qDebug() << "Calc diff image alt:" << imgIndex;
    const int postCount = mPostFeedModel.rowCount();

    if (postCount < 2)
    {
        qDebug() << "No edited posts";
        return false;
    }

    if (mDiffWatcher)
    {
        qWarning() << "Diff already running";
        return false;
    }

    const auto& editedPost = mPostFeedModel.getPost(0);
    const auto& origPost = mPostFeedModel.getPost(1);
    const auto editedImages = editedPost.getImagesIncludingRecordWithMedia();

    if (imgIndex >= editedImages.size())
    {
        qWarning() << "Edited post does not have image:" << imgIndex << "size:" << editedImages.size();
        return false;
    }

    const QString editedText = editedImages.at(imgIndex).getAlt();
    const auto origImages = origPost.getImagesIncludingRecordWithMedia();

    if (imgIndex >= origImages.size())
    {
        qWarning() << "Orig post does not have image:" << imgIndex << "size:" << origImages.size();
        return false;
    }

    const QString origText = origImages.at(imgIndex).getAlt();

    mDiffWatcher = std::make_unique<QFutureWatcher<StringUtils::LcsIndexType>>(this);
    connect(mDiffWatcher.get(), &QFutureWatcher<StringUtils::LcsIndexType>::finished, this,
            [this, imgIndex, removedColor, insertedColor, origText, editedText]{
                auto lcs = mDiffWatcher->future().result();
                processDiffImageAlt(imgIndex, removedColor, insertedColor, origText, editedText, std::move(lcs));
            });
    QFuture<StringUtils::LcsIndexType> future = QtConcurrent::run(&StringUtils::longestCommonSequence, origText, editedText);
    mDiffWatcher->setFuture(future);

    return true;
}

void PostEditHistory::processDiffImageAlt(int imgIndex, const QString& removedColor, const QString& insertedColor,
                                          const QString& origText, const QString& editedText,
                                          StringUtils::LcsIndexType lcs)
{
    auto [origDiff, editedDiff] = processDiffText(removedColor, insertedColor, origText, editedText, std::move(lcs));
    mDiffWatcher.reset();
    emit diffImageAlt(imgIndex, std::move(origDiff), std::move(editedDiff));
}

bool PostEditHistory::calcDiffVideoAlt(const QString& removedColor, const QString& insertedColor)
{
    qDebug() << "Calc diff video alt";
    const int postCount = mPostFeedModel.rowCount();

    if (postCount < 2)
    {
        qDebug() << "No edited posts";
        return false;
    }

    if (mDiffWatcher)
    {
        qWarning() << "Diff already running";
        return false;
    }

    const auto& editedPost = mPostFeedModel.getPost(0);
    const auto& origPost = mPostFeedModel.getPost(1);
    const auto editedVideo = editedPost.getVideoViewIncludingRecordWithMedia();

    if (!editedVideo)
    {
        qWarning() << "Edited post has no video";
        return false;
    }

    const QString editedText = editedVideo->getAlt();

    const auto origVideo = origPost.getVideoViewIncludingRecordWithMedia();

    if (!origVideo)
    {
        qWarning() << "Orig post has no video";
        return false;
    }

    const QString origText = origVideo->getAlt();

    mDiffWatcher = std::make_unique<QFutureWatcher<StringUtils::LcsIndexType>>(this);
    connect(mDiffWatcher.get(), &QFutureWatcher<StringUtils::LcsIndexType>::finished, this,
            [this, removedColor, insertedColor, origText, editedText]{
                auto lcs = mDiffWatcher->future().result();
                processDiffVideoAlt(removedColor, insertedColor, origText, editedText, std::move(lcs));
            });
    QFuture<StringUtils::LcsIndexType> future = QtConcurrent::run(&StringUtils::longestCommonSequence, origText, editedText);
    mDiffWatcher->setFuture(future);

    return true;
}

void PostEditHistory::processDiffVideoAlt(const QString& removedColor, const QString& insertedColor,
                         const QString& origText, const QString& editedText,
                         StringUtils::LcsIndexType lcs)
{
    auto [origDiff, editedDiff] = processDiffText(removedColor, insertedColor, origText, editedText, std::move(lcs));
    mDiffWatcher.reset();
    emit diffVideoAlt(std::move(origDiff), std::move(editedDiff));
}

PostEditHistory::DiffType PostEditHistory::processDiffText(const QString& removedColor, const QString& insertedColor,
                                                           const QString& origText, const QString& editedText,
                                                           StringUtils::LcsIndexType lcs)
{
    const QString highlightTemplate("<span style=\"background-color:%1\">%2</span>");
    const QString whitespaceTemplate("<span style=\"white-space: pre-wrap\">%1</span>");
    StringUtils::eliminateIsolatedCommons(lcs, origText, editedText, 2);

    int prevOrigIdx = -1;
    int prevEditedIdx = -1;
    int commonOrigStartIdx = 0;
    int commonEditStartIdx = 0;

    QString origDiff;
    QString editedDiff;

    for (const auto& [origIdx, editedIdx] : lcs)
    {
        if (origIdx > prevOrigIdx + 1)
        {
            if (prevOrigIdx >= 0)
            {
                const QString common = origText.sliced(commonOrigStartIdx, prevOrigIdx - commonOrigStartIdx + 1);
                origDiff.append(UnicodeFonts::toCleanedHtml(common));
            }

            commonOrigStartIdx = origIdx;

            const QString removed = origText.sliced(prevOrigIdx + 1, origIdx - prevOrigIdx - 1);
            const auto highlighted = highlightTemplate.arg(removedColor, UnicodeFonts::toCleanedHtml(removed));
            origDiff.append(highlighted);
        }

        prevOrigIdx = origIdx;

        if (editedIdx > prevEditedIdx + 1)
        {
            if (prevEditedIdx >= 0)
            {
                const QString common = editedText.sliced(commonEditStartIdx, prevEditedIdx - commonEditStartIdx + 1);
                editedDiff.append(UnicodeFonts::toCleanedHtml(common));
            }

            commonEditStartIdx = editedIdx;

            const QString inserted = editedText.sliced(prevEditedIdx + 1, editedIdx - prevEditedIdx - 1);
            const auto highlighted = highlightTemplate.arg(insertedColor, UnicodeFonts::toCleanedHtml(inserted));
            editedDiff.append(highlighted);
        }

        prevEditedIdx = editedIdx;
    }

    const QString commonOrig = origText.sliced(commonOrigStartIdx, prevOrigIdx - commonOrigStartIdx + 1);
    origDiff.append(UnicodeFonts::toCleanedHtml(commonOrig));

    if (prevOrigIdx < origText.size() - 1)
    {
        const QString removed = origText.sliced(prevOrigIdx + 1);
        const auto highlighted = highlightTemplate.arg(removedColor, UnicodeFonts::toCleanedHtml(removed));
        origDiff.append(highlighted);
    }

    const QString commonEdited = editedText.sliced(commonEditStartIdx, prevEditedIdx - commonEditStartIdx + 1);
    editedDiff.append(UnicodeFonts::toCleanedHtml(commonEdited));

    if (prevEditedIdx < editedText.size() - 1)
    {
        const QString inserted = editedText.sliced(prevEditedIdx + 1);
        const auto highlighted = highlightTemplate.arg(insertedColor, UnicodeFonts::toCleanedHtml(inserted));
        editedDiff.append(highlighted);
    }

    if (ATProto::RichTextMaster::hasContinuousWhitespace(origDiff))
        origDiff = whitespaceTemplate.arg(origDiff);

    if (ATProto::RichTextMaster::hasContinuousWhitespace(editedDiff))
        editedDiff = whitespaceTemplate.arg(editedDiff);

    qDebug() << "Orig diff:" << origDiff;
    qDebug() << "Edited diff:" << editedDiff;

    return {origDiff, editedDiff};
}

}