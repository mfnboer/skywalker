// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "community_calendar.h"
#include "community_location.h"

namespace Skywalker {

CalendarEventUri::CalendarEventUri(const ATProto::CommunityLexiconCalendar::EventUri::SharedPtr& eventUri) :
    mEventUri(eventUri)
{
}

CalendarEventUri::List CalendarEventUri::makeList(const ATProto::CommunityLexiconCalendar::EventUri::List& eventUris)
{
    CalendarEventUri::List uriList;
    uriList.reserve(eventUris.size());

    for (const auto& uri : eventUris)
        uriList.push_back(CalendarEventUri{uri});

    return uriList;
}

CalendarEvent::CalendarEvent(const ATProto::CommunityLexiconCalendar::Event::SharedPtr& event) :
    mEvent(event)
{
}

QVariantList CalendarEvent::getLocations() const
{
    if (!mEvent)
        return {};

    QVariantList locations;

    for (const auto& location : mEvent->mLocations)
    {
        if (ATProto::holdsNonNull<ATProto::CommunityLexiconCalendar::EventUri::SharedPtr>(location))
        {
            auto eventUri = std::get<ATProto::CommunityLexiconCalendar::EventUri::SharedPtr>(location);
            locations.push_back(QVariant::fromValue(CalendarEventUri{eventUri}));
        }
        else if (ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Address::SharedPtr>(location))
        {
            auto address = std::get<ATProto::CommunityLexiconLocation::Address::SharedPtr>(location);
            locations.push_back(QVariant::fromValue(LocationAddress{address}));
        }
        else if (ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Fsq::SharedPtr>(location))
        {
            auto fsq = std::get<ATProto::CommunityLexiconLocation::Fsq::SharedPtr>(location);
            locations.push_back(QVariant::fromValue(LocationFsq{fsq}));
        }
        else if (ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Geo::SharedPtr>(location))
        {
            auto geo = std::get<ATProto::CommunityLexiconLocation::Geo::SharedPtr>(location);
            locations.push_back(QVariant::fromValue(LocationGeo{geo}));
        }
        else if (ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Hthree::SharedPtr>(location))
        {
            auto hthree = std::get<ATProto::CommunityLexiconLocation::Hthree::SharedPtr>(location);
            locations.push_back(QVariant::fromValue(LocationHthree{hthree}));
        }
        else if (ATProto::holdsNonNull<ATProto::UnknownVariant::SharedPtr>(location))
        {
            auto unknown = std::get<ATProto::UnknownVariant::SharedPtr>(location);
            qWarning() << "Unknown location type:" << unknown->mType;
        }
        else
        {
            qWarning() << "Missing location";
        }
    }

    return locations;
}

bool CalendarEvent::hasPhysicalLocation() const
{
    if (!mEvent)
        return false;

    if (mEvent->mMode)
    {
        switch (mEvent->mMode->value())
        {
        case ATProto::CommunityLexiconCalendar::EventModeEnum::HYBRID:
        case ATProto::CommunityLexiconCalendar::EventModeEnum::IN_PERSON:
            return true;
        case ATProto::CommunityLexiconCalendar::EventModeEnum::VIRTUAL:
            return false;
        case ATProto::CommunityLexiconCalendar::EventModeEnum::UNKNOWN:
            break;
        }
    }

    for (const auto& location : mEvent->mLocations)
    {
        if (ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Address::SharedPtr>(location) ||
            ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Fsq::SharedPtr>(location) ||
            ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Geo::SharedPtr>(location) ||
            ATProto::holdsNonNull<ATProto::CommunityLexiconLocation::Hthree::SharedPtr>(location))
        {
            return true;
        }
    }

    return false;
}

bool CalendarEvent::hasVirtualLocation() const
{
    if (!mEvent)
        return false;

    if (mEvent->mMode)
    {
        switch (mEvent->mMode->value())
        {
        case ATProto::CommunityLexiconCalendar::EventModeEnum::IN_PERSON:
            return false;
        case ATProto::CommunityLexiconCalendar::EventModeEnum::HYBRID:
        case ATProto::CommunityLexiconCalendar::EventModeEnum::VIRTUAL:
            return true;
        case ATProto::CommunityLexiconCalendar::EventModeEnum::UNKNOWN:
            break;
        }
    }

    for (const auto& location : mEvent->mLocations)
    {
        if (ATProto::holdsNonNull<ATProto::CommunityLexiconCalendar::EventUri::SharedPtr>(location))
            return true;
    }

    return false;
}

CalendarRsvp::CalendarRsvp(const ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr& rsvp) :
    mRsvp(rsvp)
{
}

}