// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "external_view.h"
#include "atmo_rsvp.h"
#include "author_cache.h"
#include "cached_image_provider.h"
#include "content_filter.h"
#include "profile.h"

namespace Skywalker
{

ExternalView::ExternalView(const ATProto::AppBskyEmbed::ExternalViewExternal::SharedPtr& external,
                           const ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr& atmoRsvpEventRecord,
                           const ATProto::ComATProtoRepo::StrongRef::SharedPtr& webTileRef) :
    mExternal(external),
    mAtmoRsvpEventRecord(atmoRsvpEventRecord),
    mWebTileRef(webTileRef)
{}

QString ExternalView::getUri() const
{
    return mExternal ? mExternal->mUri : "";
}

QString ExternalView::getTitle() const
{
    if (!mHtmlTitle.isEmpty())
        return mHtmlTitle;

    return mExternal ? mExternal->mTitle : "";
}

QString ExternalView::getDescription() const
{
    if (!mHtmlDescription.isEmpty())
        return mHtmlDescription;

    return mExternal ? mExternal->mDescription : "";
}

QString ExternalView::getThumbUrl() const
{
    static const auto* provider = CachedImageProvider::getProvider(CachedImageProvider::THUMB_IMG);
    const QString thumbUrl = getThumbHttpUrl().toUtf8();
    return provider->createImageUrl(thumbUrl);
}

QString ExternalView::getThumbHttpUrl() const
{
    return mExternal ? mExternal->mThumb.value_or("") : "";
}

QDateTime ExternalView::getCreatedAt() const
{
    return mExternal ? mExternal->mCreatedAt.value_or(QDateTime{}) : QDateTime{};
}

QDateTime ExternalView::getUpdatedAt() const
{
    return mExternal ? mExternal->mUpdatedAt.value_or(QDateTime{}) : QDateTime{};
}

int ExternalView::getReadingTime() const
{
    return mExternal ? mExternal->mReadingTime.value_or(0) : 0;
}

ContentLabelList ExternalView::getContentLabels() const
{
    return mExternal ? ContentFilter::getContentLabels(mExternal->mLabels) : ContentLabelList{};
}

ExternalSource ExternalView::getSource() const
{
    return mExternal ? ExternalSource{mExternal->mSource} : ExternalSource{};
}

QVariant ExternalView::getAssociatedProfiles() const
{
    if (!mExternal)
        return {};

    BasicProfileList profileList;

    for (const auto& profile : mExternal->mAssociatedProfiles)
        profileList.push_back(BasicProfile{profile});

    return QVariant::fromValue(profileList);
}

QVariant ExternalView::getAtmoRsvpEvent() const
{
    if (!mAtmoRsvpEventRecord)
        return QVariant::fromValue(AtmoRsvpEvent{});

    auto event = AtmoRsvpEvent{mAtmoRsvpEventRecord};

    for (const auto& did : event.getRsvpsGoingDids())
    {
        const auto* profile = AuthorCache::instance().get(did);

        if (profile)
            event.addGoingProfile(*profile);
    }

    return QVariant::fromValue(event);
}

}
