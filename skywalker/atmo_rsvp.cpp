// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp.h"

namespace Skywalker {

AtmoRsvpEvent::AtmoRsvpEvent(const ATProto::RsvpAtmo::GetRecordOutput::SharedPtr& output) :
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

BasicProfile::List AtmoRsvpEvent::getRsvpsGoingProfiles() const
{
    BasicProfile::List going;
    going.reserve(mGoingProfiles.size());

    for (const auto& profile : mGoingProfiles)
        going.push_back(BasicProfile{profile});

    return going;
}

}