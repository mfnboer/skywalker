// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "community_enums.h"
#include <sky_bsky/strong_ref.h>
#include "lexicon/community_lexicon_calendar.h"
#include <QtQmlIntegration>

namespace Skywalker {

class CalendarEventUri
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::LocationKind kind READ getKind CONSTANT FINAL)
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString uri READ getUri FINAL)
    QML_VALUE_TYPE(calendareventuri)

public:
    using List = QList<CalendarEventUri>;
    static List makeList(const ATProto::CommunityLexiconCalendar::EventUri::List& eventUris);

    CalendarEventUri() = default;
    explicit CalendarEventUri(const ATProto::CommunityLexiconCalendar::EventUri::SharedPtr& eventUri);

    Q_INVOKABLE bool isNull() const { return mEventUri == nullptr; }
    CommunityEnums::LocationKind static getKind() { return CommunityEnums::LOCATION_EVENT_URI; }
    QString getName() const { return (mEventUri && mEventUri->mName) ? *mEventUri->mName : ""; }
    QString getUri() const { return mEventUri ? mEventUri->mUri : ""; }

private:
    ATProto::CommunityLexiconCalendar::EventUri::SharedPtr mEventUri;
};

class CalendarEvent
{
    Q_GADGET
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString description READ getDescription FINAL)
    Q_PROPERTY(QVariantList locations READ getLocations FINAL)
    Q_PROPERTY(CalendarEventUri::List uris READ getUris FINAL)
    Q_PROPERTY(QDateTime startsAt READ getStartsAt FINAL)
    Q_PROPERTY(QDateTime endsAt READ getEndsAt FINAL)
    Q_PROPERTY(QString timeZone READ getTimeZone FINAL)
    Q_PROPERTY(QDateTime createdAt READ getCreatedAt FINAL)
    QML_VALUE_TYPE(calendarevent)

public:
    CalendarEvent() = default;
    explicit CalendarEvent(const ATProto::CommunityLexiconCalendar::Event::SharedPtr& event);

    Q_INVOKABLE bool isNull() const { return mEvent == nullptr; }
    QString getName() const { return mEvent ? mEvent->mName : ""; }
    QString getDescription() const { return (mEvent && mEvent->mDescription) ? *mEvent->mDescription : ""; }
    QVariantList getLocations() const;
    CalendarEventUri::List getUris() const { return mEvent ? CalendarEventUri::makeList(mEvent->mUris) : CalendarEventUri::List{}; }
    QDateTime getStartsAt() const { return (mEvent && mEvent->mStartsAt) ? *mEvent->mStartsAt : QDateTime{}; }
    QDateTime getEndsAt() const { return (mEvent && mEvent->mEndsAt) ? *mEvent->mEndsAt : QDateTime{}; }
    QString getTimeZone() const { return  (mEvent && mEvent->mTimeZone) ? *mEvent->mTimeZone : ""; }
    QDateTime getCreatedAt() const { return mEvent ? mEvent->mCreatedAt : QDateTime{}; }

    Q_INVOKABLE bool hasPhysicalLocation() const;
    Q_INVOKABLE bool hasVirtualLocation() const;

private:
    ATProto::CommunityLexiconCalendar::Event::SharedPtr mEvent;
};

struct CalendarRsvp
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::RsvpStatus status READ getStatus FINAL)
    Q_PROPERTY(StrongRef subject READ getSubject FINAL)
    QML_VALUE_TYPE(calendarrsvp)

public:
    CalendarRsvp() = default;
    explicit CalendarRsvp(const ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr& rsvp);

    Q_INVOKABLE bool isNull() const { return mRsvp == nullptr; }
    CommunityEnums::RsvpStatus getStatus() const { return mRsvp ? CommunityEnums::RsvpStatus((int)mRsvp->mStatus) : CommunityEnums::RSVP_STATUS_UNKNOWN; }
    StrongRef getSubject() const { return mRsvp ? StrongRef(mRsvp->mSubject) : StrongRef{}; }

private:
    ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr mRsvp;
};

}
