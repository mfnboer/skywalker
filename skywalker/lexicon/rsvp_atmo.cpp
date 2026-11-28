// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "rsvp_atmo.h"
#include <atproto/lib/xjson.h>

namespace ATProto::RsvpAtmo {

HydrateRsvpsRecord::SharedPtr HydrateRsvpsRecord::fromJson(const QJsonObject& json)
{
    auto record = std::make_shared<HydrateRsvpsRecord>();
    XJsonObject xjson(json);
    record->mDid = xjson.getRequiredString("did");
    return record;
}

HydrateRsvps::SharedPtr HydrateRsvps::fromJson(const QJsonObject& json)
{
    auto rsvps = std::make_shared<HydrateRsvps>();
    XJsonObject xjson(json);
    rsvps->mGoing = xjson.getOptionalVector<HydrateRsvpsRecord>("going");
    return rsvps;
}

GetRecordOutput::SharedPtr GetRecordOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<GetRecordOutput>();
    XJsonObject xjson(json);
    output->mDid = xjson.getRequiredString("did");
    output->mUri = xjson.getRequiredString("uri");
    output->mRkey = xjson.getRequiredString("rkey");
    output->mCid = xjson.getOptionalString("cid");
    output->mValue = xjson.getOptionalObject<CommunityLexiconCalendar::Event>("value");
    output->mRsvpsCount = xjson.getOptionalInt("rsvpsCount");
    output->mRsvpsGoingCount = xjson.getOptionalInt("rsvpsGoingCount");
    output->mRsvpsInterestedCount = xjson.getOptionalInt("rsvpsInterestedCount");
    output->mRsvps = xjson.getOptionalObject<HydrateRsvps>("rsvps");
    return output;
}

}