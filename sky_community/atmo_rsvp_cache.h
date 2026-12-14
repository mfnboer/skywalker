// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "atmo_rsvp.h"
#include <sky_tools/expiry_cache.h>

namespace Skywalker {

// After updating an rsvp record, it takes a bit of time till atmo.rsvp has
// indexed the update. This cache makes sure that all views of the rsvp see
// the latest data.
class AtmoRsvpCache : public QObject
{
    Q_OBJECT

public:
    static AtmoRsvpCache& instance();

    void insert(const QString& did, const QString& eventUri, AtmoRsvpRsvp* rsvp);
    AtmoRsvpRsvp* object(const QString& did, const QString& eventUri) const;

signals:
    void rsvpInserted(const QString& eventUri);

private:
    static constexpr std::chrono::minutes EXPIRY_INTERVAL = 3min;

    explicit AtmoRsvpCache(QObject* parent = nullptr);
    void clear();

    // (did rsvp'ing, event uri) => rsvp record
    ExpiryCache<std::pair<QString, QString>, AtmoRsvpRsvp> mCache{EXPIRY_INTERVAL, 10};

    QTimer mCleanupTimer;
    static std::unique_ptr<AtmoRsvpCache> sInstance;
};

}