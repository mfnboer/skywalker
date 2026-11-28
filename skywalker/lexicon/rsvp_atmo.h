// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "lexicon/community_lexicon_calendar.h"
#include <atproto/lib/lexicon/app_bsky_actor.h>
#include <QJsonDocument>
#include <QString>

namespace ATProto::RsvpAtmo {

// rsvp.atmo.event.getRecord#hydrateRsvpRecord
struct HydrateRsvpsRecord
{
    QString mDid;

    using SharedPtr = std::shared_ptr<HydrateRsvpsRecord>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

struct HydrateRsvps
{
    HydrateRsvpsRecord::List mGoing; // optional

    using SharedPtr = std::shared_ptr<HydrateRsvps>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// rsvp.atmo.event.getRecord#output
struct GetRecordOutput
{
    QString mDid;
    QString mUri;
    QString mRkey;
    std::optional<QString> mCid;

    // Spec says "record", but we get "value"
    CommunityLexiconCalendar::Event::SharedPtr mValue; // optional
    std::optional<int> mRsvpsCount;
    std::optional<int> mRsvpsGoingCount;
    std::optional<int> mRsvpsInterestedCount;
    HydrateRsvps::SharedPtr mRsvps; // optional

    using SharedPtr = std::shared_ptr<GetRecordOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

}