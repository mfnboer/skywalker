// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "community_lexicon_location.h"
#include <atproto/lib/lexicon/com_atproto_repo.h>
#include <atproto/lib/lexicon/lexicon.h>
#include <atproto/lib/string_enum.h>
#include <QDateTime>
#include <QJsonDocument>

namespace ATProto::CommunityLexiconCalendar {

// community.lexicon.calendar.event#uri
struct EventUri
{
    std::optional<QString> mName;
    QString mUri;

    using SharedPtr = std::shared_ptr<EventUri>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.calendar.event#uri";
};

enum class EventModeEnum
{
    HYBRID,
    IN_PERSON,
    VIRTUAL,
    UNKNOWN
};
using EventMode = StringEnum<EventModeEnum, EventModeEnum::UNKNOWN>;

// community.lexicon.calendar.event
struct Event
{
    using Location = std::variant<EventUri::SharedPtr,
                                  CommunityLexiconLocation::Address::SharedPtr,
                                  CommunityLexiconLocation::Fsq::SharedPtr,
                                  CommunityLexiconLocation::Geo::SharedPtr,
                                  CommunityLexiconLocation::Hthree::SharedPtr,
                                  UnknownVariant::SharedPtr>;

    QString mName;
    std::optional<QString> mDescription;
    std::vector<Location> mLocations; // optional
    EventUri::List mUris; // optional
    std::optional<EventMode> mMode;
    std::optional<QDateTime> mStartsAt;
    std::optional<QDateTime> mEndsAt;
    std::optional<QString> mTimeZone;
    QDateTime mCreatedAt;
    QJsonObject mJson;

    using SharedPtr = std::shared_ptr<Event>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.calendar.event";
};

enum class RsvpStatusEnum
{
    INTERESTED,
    GOING,
    NOT_GOING,
    UNKNOWN
};
using RsvpStatus = StringEnum<RsvpStatusEnum, RsvpStatusEnum::UNKNOWN>;

// community.lexicon.calendar.rsvp
struct Rsvp
{
    RsvpStatus mStatus;
    ComATProtoRepo::StrongRef::SharedPtr mSubject;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<Rsvp>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.calendar.rsvp";
};

}

namespace ATProto {

template<>
std::unordered_map<QString, CommunityLexiconCalendar::EventModeEnum> CommunityLexiconCalendar::EventMode::sStringToEnumMap;

template<>
std::unordered_map<QString, CommunityLexiconCalendar::RsvpStatusEnum> CommunityLexiconCalendar::RsvpStatus::sStringToEnumMap;

}