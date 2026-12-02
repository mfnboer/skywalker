// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "post_hydrator.h"
#include "atmo_rsvp_utils.h"
#include "network_holder.h"

namespace Skywalker {

void PostHydrator::clear()
{
    mPosts = {};
    mProgressCount = 0;
    mDoneCb = {};
}

void PostHydrator::addPost(Post post)
{
    if (mProgressCount != 0)
    {
        qWarning() << "Hydration already in progress";
        return;
    }

    mPosts.emplace_back(std::move(post));
}

void PostHydrator::setPosts(std::vector<Post> posts)
{
    if (mProgressCount != 0)
    {
        qWarning() << "Hydration already in progress";
        return;
    }

    mPosts = std::move(posts);
}

void PostHydrator::setPosts(std::deque<Post> posts)
{
    if (mProgressCount != 0)
    {
        qWarning() << "Hydration already in progress";
        return;
    }

    mPosts.clear();
    mPosts.reserve(posts.size());

    for (auto& post : posts)
        mPosts.emplace_back(std::move(post));
}

void PostHydrator::hydratePosts(const DoneCb& doneCb)
{
    qDebug() << "Hydrate posts:" << mPosts.size();
    mDoneCb = doneCb;

    for (auto & post : mPosts)
    {
        ExternalView::Ptr externalView = post.getExternalView();

        if (!externalView)
        {
            RecordView::Ptr recordView = post.getRecordView();

            if (recordView)
                externalView = recordView->getExternalView();

            if (!externalView)
            {
                RecordWithMediaView::Ptr recordWithMediaView = post.getRecordWithMediaView();

                if (recordWithMediaView)
                    externalView = recordWithMediaView->getExternalView();
            }

            if (!externalView)
                continue;
        }

        if (!AtmoRsvpUtils::isAtmoRsvpUrl(externalView->getUri()))
            continue;

        const auto externalUri = externalView->getUri();
        const auto atUri = AtmoRsvpUtils::fromAtmoRsvpHttpsUrl(externalUri);

        if (!atUri.isValid())
        {
            qWarning() << "Invalid URL:" << externalUri;
            continue;
        }

        ++mProgressCount;
        hydratePost(atUri, post);
    }

    if (mProgressCount == 0)
    {
        qDebug() << "No posts to hydrate";

        if (mDoneCb)
            mDoneCb(std::move(mPosts));

        clear();
    }
}

void PostHydrator::hydratePost(const ATProto::ATUri& atUri, Post& post)
{
    qDebug() << "Hydrate post:" << post.getUri() << "atUri:" << atUri.toString() << "progress:" << mProgressCount;

    atmoRsvpClient()->getEventRecord(atUri.toString(), 5,
        [this, presence=getPresence(), &post](auto output){
            if (!presence)
                return;

            post.setAtmoRsvpEventRecord(output);
            --mProgressCount;

            qDebug() << "Hydrated post:" << post.getUri() << "progress:" << mProgressCount;

            if (mProgressCount == 0)
            {
                if (mDoneCb)
                    mDoneCb(std::move(mPosts));

                clear();
            }
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            qWarning() << "Failed to hdyrate post:" << error << " - " << message;
            --mProgressCount;

            qDebug() << "progress:" << mProgressCount;

            if (mProgressCount == 0)
            {
                if (mDoneCb)
                    mDoneCb(std::move(mPosts));

                clear();
            }
        });
}

AtmoRsvpClient* PostHydrator::atmoRsvpClient()
{
    if (!mAtmoRsvpClient)
        mAtmoRsvpClient = std::make_unique<AtmoRsvpClient>(NetworkHolder::network());

    return mAtmoRsvpClient.get();
}

}