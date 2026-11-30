// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "community_calendar.h"
#include "profile.h"
#include "lexicon/rsvp_atmo.h"
#include <QtQmlIntegration>

namespace Skywalker {

class AtmoRsvpEvent
{
    Q_GADGET
    Q_PROPERTY(CalendarEvent event READ getEvent FINAL)
    Q_PROPERTY(int rsvpsCount READ getRsvpsCount FINAL)
    Q_PROPERTY(int rsvpsGoingCount READ getRsvpsGoingCount FINAL)
    Q_PROPERTY(int rsvpsInterestedCount READ getRsvpsInterestedCount FINAL)
    Q_PROPERTY(QStringList rsvpsGoingDids READ getRsvpsGoingDids FINAL)
    Q_PROPERTY(BasicProfile::List rsvpsGoingProfiles READ getRsvpsGoingProfiles FINAL)
    QML_VALUE_TYPE(atmorsvpevent)

public:
    AtmoRsvpEvent() = default;
    explicit AtmoRsvpEvent(const ATProto::RsvpAtmo::GetRecordOutput::SharedPtr& output);

    Q_INVOKABLE bool isNull() const { return mOutput == nullptr; }
    CalendarEvent getEvent() const { return (mOutput && mOutput->mValue) ? CalendarEvent{mOutput->mValue} : CalendarEvent{}; }
    int getRsvpsCount() const { return (mOutput && mOutput->mRsvpsCount) ? *mOutput->mRsvpsCount : 0; }
    int getRsvpsGoingCount() const { return (mOutput && mOutput->mRsvpsGoingCount) ? *mOutput->mRsvpsGoingCount : 0; }
    int getRsvpsInterestedCount() const { return (mOutput && mOutput->mRsvpsInterestedCount) ? *mOutput->mRsvpsInterestedCount : 0; }
    QStringList getRsvpsGoingDids() const;
    const BasicProfile::List& getRsvpsGoingProfiles() const { return mGoingProfiles; }

    Q_INVOKABLE void addGoingProfile(BasicProfile profile) { mGoingProfiles.push_back(std::move(profile)); }
    Q_INVOKABLE QStringList getGoingDidsToResolve() const;

private:
    ATProto::RsvpAtmo::GetRecordOutput::SharedPtr mOutput;
    BasicProfile::List mGoingProfiles;
};

}