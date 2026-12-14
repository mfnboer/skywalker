// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "wrapped_skywalker.h"
#include <atproto/lib/at_uri.h>
#include <atproto/lib/repo_master.h>
#include <sky_community/atmo_rsvp.h>
#include <sky_community/atmo_rsvp_client.h>
#include <sky_tools/presence.h>

namespace Skywalker {

class AtmoRsvpClient;

class AtmoRsvpUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    Q_PROPERTY(bool statusUpdateInProgress READ getStatusUpdateInProgress NOTIFY statusUpdateInProgressChanged FINAL)
    QML_ELEMENT

public:
    explicit AtmoRsvpUtils(QObject* parent = nullptr);

    static ATProto::ATUri fromAtmoRsvpHttpsUrl(const QString& url);
    Q_INVOKABLE static bool isAtmoRsvpUrl(const QString& url);

    Q_INVOKABLE void getRsvp(const QString& eventUri);

    Q_INVOKABLE void getRsvpAuthorList(const QString& eventUri, CommunityEnums::RsvpStatus status,
                                       const QString& cursor, int modelId);

    Q_INVOKABLE void createRsvpStatus(const QString& eventUri, const QString& eventCid,
                                      CommunityEnums::RsvpStatus status);
    Q_INVOKABLE void updateRsvpStatus(CommunityEnums::RsvpStatus status, const AtmoRsvpRsvp& currentRsvp);
    Q_INVOKABLE void deleteRsvpStatus(const AtmoRsvpRsvp& currentRsvp);

    bool getStatusUpdateInProgress() const { return mStatusUpateInProgress; }
    void setStatusIpdateInProgrss(bool inProgress);

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void rsvpOk(AtmoRsvpRsvp rsvp);
    void rsvpFailed(QString error);
    void rsvpStatusOk(AtmoRsvpRsvp rsvp);
    void rsvpStatusFailed(QString error);
    void statusUpdateInProgressChanged();
    void updatedRsvpForEventUri(const QString& eventUri);

private:
    ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr createRsvpRecord(
        const ATProto::ComATProtoRepo::StrongRef::SharedPtr& ref,
        ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr rsvp) const;

    AtmoRsvpClient* atmoRsvpClient();
    ATProto::RepoMaster* repoMaster();

    std::unique_ptr<AtmoRsvpClient> mAtmoRsvpClient;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
    bool mStatusUpateInProgress = false;
};

}