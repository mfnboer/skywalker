// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "community_lexicon_calendar.h"
#include <atproto/lib/xjson.h>

namespace ATProto {

template<>
std::unordered_map<QString, CommunityLexiconCalendar::EventModeEnum> CommunityLexiconCalendar::EventMode::sStringToEnumMap = {
    { "community.lexicon.calendar.event#hybrid", CommunityLexiconCalendar::EventModeEnum::HYBRID },
    { "community.lexicon.calendar.event#inperson", CommunityLexiconCalendar::EventModeEnum::IN_PERSON },
    { "community.lexicon.calendar.event#virtual", CommunityLexiconCalendar::EventModeEnum::VIRTUAL },
};

template<>
std::unordered_map<QString, CommunityLexiconCalendar::RsvpStatusEnum> CommunityLexiconCalendar::RsvpStatus::sStringToEnumMap = {
    { "community.lexicon.calendar.rsvp#interested", CommunityLexiconCalendar::RsvpStatusEnum::INTERESTED },
    { "community.lexicon.calendar.rsvp#going", CommunityLexiconCalendar::RsvpStatusEnum::GOING },
    { "community.lexicon.calendar.rsvp#notGoing", CommunityLexiconCalendar::RsvpStatusEnum::NOT_GOING }
};

}


namespace ATProto::CommunityLexiconCalendar {

EventUri::SharedPtr EventUri::fromJson(const QJsonObject& json)
{
    auto eventUri = std::make_shared<EventUri>();
    XJsonObject xjson(json);
    eventUri->mName = xjson.getOptionalString("name");
    eventUri->mUri = xjson.getRequiredString("uri");
    return eventUri;
}

Event::SharedPtr Event::fromJson(const QJsonObject& json)
{
    auto event = std::make_shared<Event>();
    XJsonObject xjson(json);
    event->mName = xjson.getRequiredString("name");
    event->mDescription = xjson.getOptionalString("description");
    event->mLocations = xjson.getOptionalVariantList<
        EventUri,
        CommunityLexiconLocation::Address,
        CommunityLexiconLocation::Fsq,
        CommunityLexiconLocation::Geo,
        CommunityLexiconLocation::Hthree,
        UnknownVariant>("locations");
    event->mUris = xjson.getOptionalVector<EventUri>("uris");
    event->mMode = xjson.getOptionalEnum<EventMode>("mode");
    event->mStartsAt = xjson.getOptionalDateTime("startsAt");
    event->mEndsAt = xjson.getOptionalDateTime("endsAt");
    event->mTimeZone = xjson.getOptionalString("timezone");
    event->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    event->mJson = json;
    return event;
}

QJsonObject Rsvp::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("status", mStatus.toString());
    json.insert("subject", mSubject->toJson());
    return json;
}

Rsvp::SharedPtr Rsvp::fromJson(const QJsonObject& json)
{
    auto rsvp = std::make_shared<Rsvp>();
    XJsonObject xjson(json);
    rsvp->mStatus = xjson.getRequiredEnum<RsvpStatus>("status");
    rsvp->mSubject = xjson.getRequiredObject<ComATProtoRepo::StrongRef>("subject");
    rsvp->mJson = json;
    return rsvp;
}

}