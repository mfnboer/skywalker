// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp_utils.h"
#include "network_holder.h"
#include <atproto/lib/at_regex.h>
#include <QRegularExpression>

namespace Skywalker {

AtmoRsvpUtils::AtmoRsvpUtils(QObject* parent) :
    WrappedSkywalker(parent)
{
}

// TODO: did instead of handle
ATProto::ATUri AtmoRsvpUtils::fromAtmoRsvpHttpsUrl(const QString& url)
{
    static const QRegularExpression atmoEventHandleUrlRE(
        QString(R"(^https:\/\/atmo\.rsvp\/p\/(?<handle>%1)\/e\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::HANDLE.pattern(),
            ATProto::ATRegex::RKEY.pattern()));

    static const QRegularExpression atmoEventDidUrlRE(
        QString(R"(^https:\/\/atmo\.rsvp\/p\/(?<did>%1)\/e\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::DID.pattern(),
            ATProto::ATRegex::RKEY.pattern()));

    ATProto::ATUri atUri;
    auto match = atmoEventHandleUrlRE.match(url);

    if (match.hasMatch())
    {
        atUri.setAuthority(match.captured("handle"));
        atUri.setAuthorityIsHandle(true);
    }
    else
    {
        match = atmoEventDidUrlRE.match(url);

        if (!match.hasMatch())
            return {};

        atUri.setAuthority(match.captured("did"));
    }

    atUri.setCollection(ATProto::CommunityLexiconCalendar::Event::TYPE);
    atUri.setRKey(match.captured("rkey"));
    return atUri;
}

bool AtmoRsvpUtils::isAtmoRsvpUrl(const QString& url)
{
    const auto atUri = fromAtmoRsvpHttpsUrl(url);
    return atUri.isValid();
}

void AtmoRsvpUtils::getEvent(const QString& atmoRsvpUrl)
{
    qDebug() << "Get event:" << atmoRsvpUrl;
    const auto atUri = fromAtmoRsvpHttpsUrl(atmoRsvpUrl);

    if (!atUri.isValid())
    {
        qWarning() << "Invalid URL:" << atmoRsvpUrl;
        return;
    }

    atmoRsvpClient()->getEventRecord(atUri.toString(), 5,
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            AtmoRsvpEvent event(output);
            qDebug() << "Got event:" << event.getEvent().getName() << event.getEvent().getStartsAt();
            getGoingProfiles(event);
        },
        [](const QString& error, const QString& message){
            qWarning() << "Failed to get event:" << error << " - " << message;
        });
}

void AtmoRsvpUtils::getGoingProfiles(AtmoRsvpEvent& event)
{
    const auto dids = event.getRsvpsGoingDids();

    if (dids.empty())
    {
        qDebug() << "No going DIDs";
        emit eventOk(event);
        return;
    }

    if (!bskyClient())
    {
        qWarning() << "No bsky client";
        emit eventOk(event);
        return;
    }

    const auto goingDids = std::vector<QString>{dids.cbegin(), dids.cend()};

    bskyClient()->getProfiles(goingDids,
        [this, presence=getPresence(), event](ATProto::AppBskyActor::GetProfilesOutput::SharedPtr output){
            if (!presence)
                return;

            AtmoRsvpEvent newEvent = event;

            for (const auto& profile : output->mProfiles)
            {
                BasicProfile basicProfile{profile};
                newEvent.addGoingProfile(std::move(basicProfile));
            }

            emit eventOk(newEvent);
        },
        [this, presence=getPresence(), event](const QString& error, const QString& message){
            qWarning() << "Failed to get profiles:" << error << " - " << message;

            if (!presence)
                return;

            // We got the event, but could not hydrate profiles. Just sent the event.
            emit eventOk(event);
        });
}

AtmoRsvpClient* AtmoRsvpUtils::atmoRsvpClient()
{
    if (!mAtmoRsvpClient)
        mAtmoRsvpClient = std::make_unique<AtmoRsvpClient>(NetworkHolder::network());

    return mAtmoRsvpClient.get();
}

}