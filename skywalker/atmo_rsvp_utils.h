// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "presence.h"
#include "atmo_rsvp.h"
#include "atmo_rsvp_client.h"
#include "wrapped_skywalker.h"
#include <atproto/lib/at_uri.h>
#include <atproto/lib/repo_master.h>

namespace Skywalker {

class AtmoRsvpClient;

class AtmoRsvpUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    Q_PROPERTY(bool statusUpdateInProgress READ getStatusUpdateInProgress NOTIFY statusUpdateInProgressChanged FINAL)
    Q_PROPERTY(QString updatedRsvpForEventUri READ getUpdatedRsvpForEventUri NOTIFY updatedRsvpForEventUriChanged FINAL)
    QML_ELEMENT

public:
    explicit AtmoRsvpUtils(QObject* parent = nullptr);

    static ATProto::ATUri fromAtmoRsvpHttpsUrl(const QString& url);
    Q_INVOKABLE static bool isAtmoRsvpUrl(const QString& url);

    Q_INVOKABLE void getRsvp(const QString& eventUri);
    Q_INVOKABLE void createRsvpStatus(const QString& eventUri, const QString& eventCid,
                                      CommunityEnums::RsvpStatus status);
    Q_INVOKABLE void updateRsvpStatus(CommunityEnums::RsvpStatus status, const AtmoRsvpRsvp& currentRsvp);
    Q_INVOKABLE void deleteRsvpStatus(const AtmoRsvpRsvp& currentRsvp);

    bool getStatusUpdateInProgress() const { return mStatusUpateInProgress; }
    void setStatusIpdateInProgrss(bool inProgress);

    const QString& getUpdatedRsvpForEventUri() const { return mUpdatedRsvpForEventUri; }
    void setUpdatedRsvpForEventUri(const QString& uri);

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void rsvpOk(AtmoRsvpRsvp rsvp);
    void rsvpFailed(QString error);
    void rsvpStatusOk(AtmoRsvpRsvp rsvp);
    void rsvpStatusFailed(QString error);
    void statusUpdateInProgressChanged();
    void updatedRsvpForEventUriChanged();

private:
    ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr createRsvpRecord(
        const ATProto::ComATProtoRepo::StrongRef::SharedPtr& ref,
        ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr rsvp) const;

    AtmoRsvpClient* atmoRsvpClient();
    ATProto::RepoMaster* repoMaster();

    std::unique_ptr<AtmoRsvpClient> mAtmoRsvpClient;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
    bool mStatusUpateInProgress = false;
    QString mUpdatedRsvpForEventUri;
};

}