// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "lexicon/community_lexicon_calendar.h"
#include <QObject>
#include <QtQml>

namespace Skywalker {

class CommunityEnums : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum LocationKind
    {
        LOCATION_ADDRESS,
        LOCATION_FSQ,
        LOCATION_GEO,
        LOCATION_HTHREE,
        LOCATION_EVENT_URI
    };
    Q_ENUM(LocationKind)

    enum RsvpStatus
    {
        RSVP_STATUS_INTERESTED = (int)ATProto::CommunityLexiconCalendar::RsvpStatusEnum::INTERESTED,
        RSVP_STATUS_GOING = (int)ATProto::CommunityLexiconCalendar::RsvpStatusEnum::GOING,
        RSVP_STATUS_NOT_GOING = (int)ATProto::CommunityLexiconCalendar::RsvpStatusEnum::NOT_GOING,
        RSVP_STATUS_UNKNOWN = (int)ATProto::CommunityLexiconCalendar::RsvpStatusEnum::UNKNOWN
    };
    Q_ENUM(RsvpStatus)
};

}