// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "presence.h"
#include "atmo_rsvp.h"
#include "atmo_rsvp_client.h"
#include "wrapped_skywalker.h"
#include <atproto/lib/at_uri.h>

namespace Skywalker {

class AtmoRsvpClient;

class AtmoRsvpUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit AtmoRsvpUtils(QObject* parent = nullptr);

    static ATProto::ATUri fromAtmoRsvpHttpsUrl(const QString& url);
    Q_INVOKABLE static bool isAtmoRsvpUrl(const QString& url);

    Q_INVOKABLE void getEvent(const QString& atmoRsvpUrl);

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void eventOk(AtmoRsvpEvent event);

private:
    void getGoingProfiles(AtmoRsvpEvent& event);
    AtmoRsvpClient* atmoRsvpClient();

    std::unique_ptr<AtmoRsvpClient> mAtmoRsvpClient;
};

}