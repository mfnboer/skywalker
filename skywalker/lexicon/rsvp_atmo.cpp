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

EventGetRecordOutput::SharedPtr EventGetRecordOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<EventGetRecordOutput>();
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

RsvpListRecordsRecord::SharedPtr RsvpListRecordsRecord::fromJson(const QJsonObject& json)
{
    auto record = std::make_shared<RsvpListRecordsRecord>();
    XJsonObject xjson(json);
    record->mDid = xjson.getRequiredString("did");
    record->mUri = xjson.getRequiredString("uri");
    record->mRkey = xjson.getRequiredString("rkey");
    record->mCid = xjson.getOptionalString("cid");
    record->mValue = xjson.getOptionalObject<CommunityLexiconCalendar::Rsvp>("value");
    return record;
}

RsvpListRecordsOutput::SharedPtr RsvpListRecordsOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<RsvpListRecordsOutput>();
    XJsonObject xjson(json);
    output->mCursor = xjson.getOptionalString("cursor");
    output->mRecords = xjson.getRequiredVector<RsvpListRecordsRecord>("records");
    return output;
}

}