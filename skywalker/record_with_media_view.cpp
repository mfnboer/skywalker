// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "external_view.h"
#include "link_utils.h"
#include "record_with_media_view.h"
#include "video_view.h"

namespace Skywalker {

RecordWithMediaView::RecordWithMediaView(const ATProto::AppBskyEmbed::RecordWithMediaView::SharedPtr& view,
                                         const ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr atmoRsvpEventRecord,
                                         const QString& webTileUri) :
    mView(view),
    mAtmoRsvpEventRecord(atmoRsvpEventRecord),
    mWebTileUri(webTileUri)
{}

RecordView& RecordWithMediaView::getRecord() const
{
    static RecordView NULL_RECORD_VIEW;

    if (mRecordView)
        return *mRecordView;

    if (!mView)
        return NULL_RECORD_VIEW;

    const_cast<RecordWithMediaView*>(this)->mRecordView = std::make_shared<RecordView>(*mView->mRecord);
    return *mRecordView;
}

RecordView::SharedPtr RecordWithMediaView::getRecordPtr() const
{
    if (mRecordView)
        return mRecordView;

    getRecord();

    return mRecordView;
}

void RecordWithMediaView::setRecord(const RecordView::SharedPtr& record)
{
    mRecordView = record;
}

bool RecordWithMediaView::hasUnknownEmbed() const
{
    return (mView && ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(mView->mMedia));
}

QString RecordWithMediaView::getUnknownEmbedType() const
{
    if (!hasUnknownEmbed())
        return {};

    return std::get<ATProto::UnknownVariant::SharedPtr>(mView->mMedia)->mType;
}

bool RecordWithMediaView::hasEditedAltText(int index) const
{
    if (index < 0 || index > (int)mEditedAltTexts.size() - 1)
        return false;

    return mEditedAltTexts[index];
}

QList<ImageView> RecordWithMediaView::getImages() const
{
    if (!mImages.empty())
        return mImages;

    if (!mView)
        return {};

    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(mView->mMedia))
    {
        const auto& imagesView = std::get<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(mView->mMedia);
        QList<ImageView> images;

        for (int i = 0; i < (int)imagesView->mImages.size(); ++i)
        {
            const auto& img = imagesView->mImages[i];
            ImageView view(img);
            view.setEditedAltText(hasEditedAltText(i));
            images.append(view);
        }

        return images;
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(mView->mMedia))
    {
        const auto& galleryView = std::get<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(mView->mMedia);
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

        return images;
    }

    return {};
}

bool RecordWithMediaView::hasImages() const
{
    if (!mImages.empty())
        return true;

    if (!mView)
        return false;

    return ATProto::holdsNonNull<ATProto::AppBskyEmbed::ImagesView::SharedPtr>(mView->mMedia) ||
           ATProto::holdsNonNull<ATProto::AppBskyEmbed::GalleryView::SharedPtr>(mView->mMedia);
}

QVariant RecordWithMediaView::getVideo() const
{
    auto videoView = getVideoView();

    if (!videoView)
        return {};

    return QVariant::fromValue(*videoView);
}

VideoView::Ptr RecordWithMediaView::getVideoView() const
{
    if (!mVideo.isNull())
        return std::make_unique<VideoView>(mVideo);

    if (!mView || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::VideoView::SharedPtr>(mView->mMedia))
        return {};

    const auto& video = std::get<ATProto::AppBskyEmbed::VideoView::SharedPtr>(mView->mMedia);
    auto view = std::make_unique<VideoView>(video);
    view->setEditedAltText(hasEditedAltText(0));
    return view;
}

bool RecordWithMediaView::hasVideo() const
{
    if (!mVideo.isNull())
        return true;

    if (!mView)
        return false;

    return ATProto::holdsNonNull<ATProto::AppBskyEmbed::VideoView::SharedPtr>(mView->mMedia);
}

QVariant RecordWithMediaView::getExternal() const
{
    auto externalView = getExternalView();

    if (!externalView)
        return {};

    return QVariant::fromValue(*externalView);
}

ExternalView::Ptr RecordWithMediaView::getExternalView() const
{
    if (!mExternal.isNull())
        return std::make_unique<ExternalView>(mExternal);

    if (!mView || !ATProto::holdsNonNull<ATProto::AppBskyEmbed::ExternalView::SharedPtr>(mView->mMedia))
        return {};

    const auto& external = std::get<ATProto::AppBskyEmbed::ExternalView::SharedPtr>(mView->mMedia)->mExternal;
    const QString tileUri = !mWebTileUri.isEmpty() ? mWebTileUri : LinkUtils::isWebTileLink(external->mUri).toString();
    return std::make_unique<ExternalView>(external, mAtmoRsvpEventRecord, tileUri);
}

}
