// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <sky_community/community_calendar.h>
#include "profile.h"
#include <atproto/lib/lexicon/rsvp_atmo.h>
#include <QtQmlIntegration>

namespace Skywalker {

class AtmoRsvpEvent
{
    Q_GADGET
    Q_PROPERTY(QString uri READ getUri FINAL)
    Q_PROPERTY(QString cid READ getCid FINAL)
    Q_PROPERTY(CalendarEvent event READ getEvent FINAL)
    Q_PROPERTY(int rsvpsCount READ getRsvpsCount FINAL)
    Q_PROPERTY(int rsvpsGoingCount READ getRsvpsGoingCount FINAL)
    Q_PROPERTY(int rsvpsInterestedCount READ getRsvpsInterestedCount FINAL)
    Q_PROPERTY(QStringList rsvpsGoingDids READ getRsvpsGoingDids FINAL)
    Q_PROPERTY(BasicProfile::List rsvpsGoingProfiles READ getRsvpsGoingProfiles FINAL)
    QML_VALUE_TYPE(atmorsvpevent)

public:
    AtmoRsvpEvent() = default;
    explicit AtmoRsvpEvent(const ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr& output);

    Q_INVOKABLE bool isNull() const { return mOutput == nullptr; }
    QString getUri() const { return mOutput ? mOutput->mUri : ""; }
    QString getCid() const { return (mOutput && mOutput->mCid) ? *mOutput->mCid : ""; }
    CalendarEvent getEvent() const { return (mOutput && mOutput->mValue) ? CalendarEvent{mOutput->mValue} : CalendarEvent{}; }
    int getRsvpsCount() const { return (mOutput && mOutput->mRsvpsCount) ? *mOutput->mRsvpsCount : 0; }
    int getRsvpsGoingCount() const { return (mOutput && mOutput->mRsvpsGoingCount) ? *mOutput->mRsvpsGoingCount : 0; }
    int getRsvpsInterestedCount() const { return (mOutput && mOutput->mRsvpsInterestedCount) ? *mOutput->mRsvpsInterestedCount : 0; }
    QStringList getRsvpsGoingDids() const;
    const BasicProfile::List& getRsvpsGoingProfiles() const { return mGoingProfiles; }

    Q_INVOKABLE void addGoingProfile(BasicProfile profile) { mGoingProfiles.push_back(std::move(profile)); }
    Q_INVOKABLE QStringList getGoingDidsToResolve() const;

private:
    ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr mOutput;
    BasicProfile::List mGoingProfiles;
};

class AtmoRsvpRsvp {
    Q_GADGET
    Q_PROPERTY(QString uri READ getUri FINAL)
    Q_PROPERTY(CalendarRsvp rsvp READ getRsvp FINAL)
    QML_VALUE_TYPE(atmorsvprsvp)

public:
    AtmoRsvpRsvp() = default;
    explicit AtmoRsvpRsvp(const ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr& record);

    Q_INVOKABLE bool isNull() const { return mRecord == nullptr; }
    QString getUri() const { return mRecord ? mRecord->mUri : ""; }
    CalendarRsvp getRsvp() const { return (mRecord && mRecord->mValue) ? CalendarRsvp{mRecord->mValue} : CalendarRsvp{}; }

private:
    ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr mRecord;
};

}