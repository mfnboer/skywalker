// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "atmo_rsvp.h"
#include "expiry_cache.h"

namespace Skywalker {

class AtmoRsvpCache : public QObject
{
    Q_OBJECT

public:
    static AtmoRsvpCache& instance();

    void insert(const QString& eventUri, AtmoRsvpRsvp* rsvp);
    AtmoRsvpRsvp* object(const QString& eventUri) const;

signals:
    void rsvpInserted(const QString& eventUri);

private:
    explicit AtmoRsvpCache(QObject* parent = nullptr);

    ExpiryCache<QString, AtmoRsvpRsvp> mCache{5min, 20};

    static std::unique_ptr<AtmoRsvpCache> sInstance;
};

}