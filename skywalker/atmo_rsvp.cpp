// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp.h"

namespace Skywalker {

AtmoRsvpEvent::AtmoRsvpEvent(const ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr& output) :
    mOutput(output)
{
}

QStringList AtmoRsvpEvent::getRsvpsGoingDids() const
{
    if (!mOutput || !mOutput->mRsvps)
        return {};

    QStringList going;
    going.reserve(mOutput->mRsvps->mGoing.size());

    for (const auto& rsvpRecord : mOutput->mRsvps->mGoing)
        going.push_back(rsvpRecord->mDid);

    return going;
}

QStringList AtmoRsvpEvent::getGoingDidsToResolve() const
{
    auto didList = getRsvpsGoingDids();

    if (didList.empty())
        return {};

    std::unordered_set<QString> resolvedDids;

    for (const auto& profile : mGoingProfiles)
        resolvedDids.insert(profile.getDid());

    for (auto it = didList.begin(); it != didList.end(); )
    {
        if (resolvedDids.contains(*it))
            it = didList.erase(it);
        else
            ++it;
    }

    return didList;
}

AtmoRsvpRsvp::AtmoRsvpRsvp(const ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr& record) :
    mRecord(record)
{
}

}